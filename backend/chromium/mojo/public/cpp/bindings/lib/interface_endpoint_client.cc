// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/public/cpp/bindings/interface_endpoint_client.h"

#include <stdint.h>

#include <map>
#include <optional>
#include <string_view>
#include <tuple>
#include <vector>

#include "base/check.h"
#include "base/debug/alias.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/logging.h"
#include "base/memory/ptr_util.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/metrics/histogram_functions.h"
#include "base/synchronization/lock.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/bind_post_task.h"
#include "base/task/common/task_annotator.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool/thread_pool_instance.h"
#include "base/threading/thread_local.h"
#include "base/timer/timer.h"
#include "base/trace_event/interned_args_helper.h"
#include "base/trace_event/typed_macros.h"
#include "build/build_config.h"
#include "mojo/public/cpp/bindings/associated_group.h"
#include "mojo/public/cpp/bindings/associated_group_controller.h"
#include "mojo/public/cpp/bindings/connection_group.h"
#include "mojo/public/cpp/bindings/connection_group_ref.h"
#include "mojo/public/cpp/bindings/interface_endpoint_controller.h"
#include "mojo/public/cpp/bindings/lib/task_runner_helper.h"
#include "mojo/public/cpp/bindings/lib/validation_util.h"
#include "mojo/public/cpp/bindings/sync_call_restrictions.h"
#include "mojo/public/cpp/bindings/sync_event_watcher.h"
#include "mojo/public/cpp/bindings/thread_safe_proxy.h"
#include "third_party/perfetto/protos/perfetto/trace/track_event/chrome_mojo_event_info.pbzero.h"

namespace mojo {

// ----------------------------------------------------------------------------

namespace {

constinit thread_local base::HistogramBase* g_end_to_end_metric = nullptr;

// A helper to expose a subset of an InterfaceEndpointClient's functionality
// through a thread-safe interface. Used by SharedRemote.
class ThreadSafeInterfaceEndpointClientProxy : public ThreadSafeProxy {
 public:
  // Constructs a new ThreadSafeProxy which operates on `endpoint` exclusively
  // from within tasks on `task_runner`. The endpoint must also have been
  // constructed to run on `task_runner`.
  ThreadSafeInterfaceEndpointClientProxy(
      base::WeakPtr<InterfaceEndpointClient> endpoint,
      scoped_refptr<ThreadSafeProxy::Target> target,
      const AssociatedGroup& associated_group,
      scoped_refptr<base::SequencedTaskRunner> task_runner,
      const base::Location& location)
      : endpoint_(std::move(endpoint)),
        target_(std::move(target)),
        associated_group_(associated_group),
        task_runner_(std::move(task_runner)),
        location_(location) {}

  ThreadSafeInterfaceEndpointClientProxy(
      const ThreadSafeInterfaceEndpointClientProxy&) = delete;
  ThreadSafeInterfaceEndpointClientProxy& operator=(
      const ThreadSafeInterfaceEndpointClientProxy&) = delete;

  // ThreadSafeProxy:
  void SendMessage(Message& message) override {
    message.SerializeHandles(associated_group_.GetController());
    task_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&ThreadSafeInterfaceEndpointClientProxy::ForwardMessage,
                       this, std::move(message)));
  }

  void SendMessageWithResponder(
      Message& message,
      std::unique_ptr<MessageReceiver> responder) override;

 private:
  ~ThreadSafeInterfaceEndpointClientProxy() override {
    // If there are ongoing sync calls signal their completion now.
    base::AutoLock l(sync_calls_->lock);
    for (ThreadSafeInterfaceEndpointClientProxy::SyncResponseInfo*
             pending_response : sync_calls_->pending_responses) {
      pending_response->event.Signal();
    }
  }

  // Data that we need to share between the sequences involved in a sync call.
  struct SyncResponseInfo
      : public base::RefCountedThreadSafe<SyncResponseInfo> {
    SyncResponseInfo() = default;

    Message message;
    bool received = false;
    base::WaitableEvent event{base::WaitableEvent::ResetPolicy::MANUAL,
                              base::WaitableEvent::InitialState::NOT_SIGNALED};

   private:
    friend class base::RefCountedThreadSafe<SyncResponseInfo>;

    ~SyncResponseInfo() = default;
  };

  // A MessageReceiver that signals |response| when it either accepts the
  // response message, or is destructed.
  class SyncResponseSignaler : public MessageReceiver {
   public:
    explicit SyncResponseSignaler(scoped_refptr<SyncResponseInfo> response)
        : response_(std::move(response)) {}

    ~SyncResponseSignaler() override {
      // If Accept() was not called we must still notify the waiter that the
      // sync call is finished.
      if (response_) {
        response_->event.Signal();
      }
    }

    bool Accept(Message* message) override {
      response_->message = std::move(*message);
      response_->received = true;
      response_->event.Signal();
      response_ = nullptr;
      return true;
    }

   private:
    scoped_refptr<SyncResponseInfo> response_;
  };

  // A record of the pending sync responses for canceling pending sync calls
  // when the owning ThreadSafeForwarder is destructed.
  struct InProgressSyncCalls
      : public base::RefCountedThreadSafe<InProgressSyncCalls> {
    InProgressSyncCalls() = default;

    // |lock| protects access to |pending_responses|.
    base::Lock lock;
    std::vector<raw_ptr<SyncResponseInfo, VectorExperimental>> pending_responses
        GUARDED_BY(lock);

   private:
    friend class base::RefCountedThreadSafe<InProgressSyncCalls>;

    ~InProgressSyncCalls() = default;
  };

  class ForwardToCallingThread : public MessageReceiver {
   public:
    explicit ForwardToCallingThread(std::unique_ptr<MessageReceiver> responder,
                                    const base::Location& location)
        : responder_(std::move(responder)),
          caller_task_runner_(base::SequencedTaskRunner::GetCurrentDefault()),
          location_(location) {}

    ~ForwardToCallingThread() override {
      caller_task_runner_->DeleteSoon(location_, std::move(responder_));
    }

   private:
    bool Accept(Message* message) override {
      // `this` will be deleted immediately after this method returns. We must
      // relinquish ownership of `responder_` so it doesn't get deleted.
      caller_task_runner_->PostTask(
          location_,
          base::BindOnce(&ForwardToCallingThread::CallAcceptAndDeleteResponder,
                         std::move(responder_), std::move(*message)));
      return true;
    }

    static void CallAcceptAndDeleteResponder(
        std::unique_ptr<MessageReceiver> responder,
        Message message) {
      std::ignore = responder->Accept(&message);
    }

    std::unique_ptr<MessageReceiver> responder_;
    scoped_refptr<base::SequencedTaskRunner> caller_task_runner_;
    const base::Location location_;
  };

  class ForwardSameThreadResponder : public MessageReceiver {
   public:
    explicit ForwardSameThreadResponder(
        scoped_refptr<ThreadSafeProxy> proxy,
        std::unique_ptr<MessageReceiver> responder)
        : proxy_(std::move(proxy)), responder_(std::move(responder)) {}

    ~ForwardSameThreadResponder() override = default;

   private:
    bool Accept(Message* message) override {
      // If we're the only remaining ref, don't bother accepting the reply.
      if (proxy_->HasOneRef()) {
        return false;
      }

      return responder_->Accept(message);
    }

    const scoped_refptr<ThreadSafeProxy> proxy_;
    const std::unique_ptr<MessageReceiver> responder_;
  };

  void ForwardMessage(Message message) {
    DCHECK(task_runner_->RunsTasksInCurrentSequence());
    if (!endpoint_) {
      return;
    }

    endpoint_->SendMessage(&message, /*is_control_message=*/false);
  }

  void ForwardMessageWithResponder(
      Message message,
      InterfaceEndpointClient::SyncSendMode sync_send_mode,
      std::unique_ptr<MessageReceiver> responder) {
    DCHECK(task_runner_->RunsTasksInCurrentSequence());
    if (!endpoint_) {
      return;
    }

    endpoint_->SendMessageWithResponder(&message, /*is_control_message=*/false,
                                        sync_send_mode, std::move(responder));
  }

  const base::WeakPtr<InterfaceEndpointClient> endpoint_;
  const scoped_refptr<ThreadSafeProxy::Target> target_;
  AssociatedGroup associated_group_;
  const scoped_refptr<base::SequencedTaskRunner> task_runner_;
  const scoped_refptr<InProgressSyncCalls> sync_calls_{
      base::MakeRefCounted<InProgressSyncCalls>()};
  const base::Location location_;
};

void DetermineIfEndpointIsConnected(
    const base::WeakPtr<InterfaceEndpointClient>& client,
    base::OnceCallback<void(bool)> callback) {
  std::move(callback).Run(client && !client->encountered_error());
}

// When receiving an incoming message which expects a repsonse,
// InterfaceEndpointClient creates a ResponderThunk object and passes it to the
// incoming message receiver. When the receiver finishes processing the message,
// it can provide a response using this object.
class ResponderThunk : public MessageReceiverWithStatus {
 public:
  explicit ResponderThunk(
      const base::WeakPtr<InterfaceEndpointClient>& endpoint_client,
      scoped_refptr<base::SequencedTaskRunner> runner)
      : endpoint_client_(endpoint_client),
        accept_was_invoked_(false),
        task_runner_(std::move(runner)) {}

  ResponderThunk(const ResponderThunk&) = delete;
  ResponderThunk& operator=(const ResponderThunk&) = delete;

  ~ResponderThunk() override {
    if (!accept_was_invoked_) {
      // The Service handled a message that was expecting a response
      // but did not send a response.
      // We raise an error to signal the calling application that an error
      // condition occurred. Without this the calling application would have no
      // way of knowing it should stop waiting for a response.
      if (task_runner_->RunsTasksInCurrentSequence()) {
        // Please note that even if this code is run from a different task
        // runner on the same thread as |task_runner_|, it is okay to directly
        // call InterfaceEndpointClient::RaiseError(), because it will raise
        // error from the correct task runner asynchronously.
        if (endpoint_client_) {
          endpoint_client_->RaiseError();
        }
      } else {
        // Instantiate a ScopedFizzleBlockShutdownTasks to allow this PostTask
        // to fizzle if it happens after shutdown and the endpoint is bound to a
        // BLOCK_SHUTDOWN sequence. ref. crbug.com/1442134
        base::ThreadPoolInstance::ScopedFizzleBlockShutdownTasks fizzler;
        task_runner_->PostTask(
            FROM_HERE, base::BindOnce(&InterfaceEndpointClient::RaiseError,
                                      endpoint_client_));
      }
    }
  }

  // Allows this thunk to be attached to a ConnectionGroup as a means of keeping
  // the group from idling while the response is pending.
  void set_connection_group(ConnectionGroupRef connection_group) {
    connection_group_ = std::move(connection_group);
  }

  // MessageReceiver implementation:
  bool PrefersSerializedMessages() override {
    return endpoint_client_ && endpoint_client_->PrefersSerializedMessages();
  }

  bool Accept(Message* message) override {
    DCHECK(task_runner_->RunsTasksInCurrentSequence());
    accept_was_invoked_ = true;
    DCHECK(message->has_flag(Message::kFlagIsResponse));

    bool result = false;

    if (endpoint_client_) {
      result = endpoint_client_->Accept(message);
    }

    return result;
  }

  // MessageReceiverWithStatus implementation:
  bool IsConnected() override {
    DCHECK(task_runner_->RunsTasksInCurrentSequence());
    return endpoint_client_ && !endpoint_client_->encountered_error();
  }

  void IsConnectedAsync(base::OnceCallback<void(bool)> callback) override {
    if (task_runner_->RunsTasksInCurrentSequence()) {
      DetermineIfEndpointIsConnected(endpoint_client_, std::move(callback));
    } else {
      task_runner_->PostTask(
          FROM_HERE, base::BindOnce(&DetermineIfEndpointIsConnected,
                                    endpoint_client_, std::move(callback)));
    }
  }

 private:
  base::WeakPtr<InterfaceEndpointClient> endpoint_client_;
  bool accept_was_invoked_;
  scoped_refptr<base::SequencedTaskRunner> task_runner_;
  ConnectionGroupRef connection_group_;
};

}  // namespace

// ----------------------------------------------------------------------------

// A receiver or one-way endpoint never needs a response map or its lock.
// A SharedRemote sync request has an asynchronous binding-side callback.
// Record the expected wire type with that callback, without a second index.
struct InterfaceEndpointClient::AsyncReplies {
  struct Pending {
    uint32_t message_name;
    bool is_sync;
    std::unique_ptr<MessageReceiver> responder;
  };
  using Map = std::map<uint64_t, Pending>;

  void Add(uint64_t id, Pending reply) {
    base::AutoLock guard(lock);
    pending.emplace(id, std::move(reply));
  }

  std::optional<Pending> Take(uint64_t id) {
    base::AutoLock guard(lock);
    auto it = pending.find(id);
    if (it == pending.end()) {
      return std::nullopt;
    }
    auto result = std::move(it->second);
    pending.erase(it);
    return result;
  }

  bool empty() {
    base::AutoLock guard(lock);
    return pending.empty();
  }

  void Drain(Map& out) {
    base::AutoLock guard(lock);
    out.swap(pending);
  }

 private:
  base::Lock lock;
  Map pending GUARDED_BY(lock);
};

// Each waiting call owns its response on the stack until its nested dispatch
// ends. A reply may satisfy an outer call while an inner one is waiting.
struct InterfaceEndpointClient::SyncWait {
  uint64_t request_id;
  uint32_t message_name;
  raw_ptr<SyncWait> outer;
  bool received = false;
  Message response;
};

bool InterfaceEndpointClient::has_pending_responders() const {
  CHECK(sequence_checker_.CalledOnValidSequence());
  return sync_wait_ || (async_replies_ && !async_replies_->empty());
}

void InterfaceEndpointClient::set_connection_error_handler(
    base::OnceClosure error_handler) {
  CHECK(sequence_checker_.CalledOnValidSequence());
  error_handler_ = std::move(error_handler);
}

void InterfaceEndpointClient::set_connection_error_with_reason_handler(
    ConnectionErrorWithReasonCallback error_handler) {
  CHECK(sequence_checker_.CalledOnValidSequence());
  error_handler_ = std::move(error_handler);
}

void InterfaceEndpointClient::set_connection_error_with_reason_and_result_handler(
    ConnectionErrorWithReasonAndResultCallback error_handler) {
  CHECK(sequence_checker_.CalledOnValidSequence());
  error_handler_ = std::move(error_handler);
}

InterfaceEndpointClient::HandleIncomingMessageThunk::HandleIncomingMessageThunk(
    InterfaceEndpointClient* owner)
    : owner_(owner) {}

InterfaceEndpointClient::HandleIncomingMessageThunk::
    ~HandleIncomingMessageThunk() {}

bool InterfaceEndpointClient::HandleIncomingMessageThunk::Accept(
    Message* message) {
  return owner_->HandleValidatedMessage(message);
}

// ----------------------------------------------------------------------------

void ThreadSafeInterfaceEndpointClientProxy::SendMessageWithResponder(
    Message& message,
    std::unique_ptr<MessageReceiver> responder) {
  message.SerializeHandles(associated_group_.GetController());

  // Async messages are always posted (even if `task_runner_` runs tasks on
  // this sequence) to guarantee that two async calls can't be reordered.
  if (!message.has_flag(Message::kFlagIsSync)) {
    auto reply_forwarder = std::make_unique<ForwardToCallingThread>(
        std::move(responder), location_);
    task_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&ThreadSafeInterfaceEndpointClientProxy ::
                           ForwardMessageWithResponder,
                       this, std::move(message),
                       InterfaceEndpointClient::SyncSendMode::kForceAsync,
                       std::move(reply_forwarder)));
    return;
  }

  // If the Remote is bound to this sequence, send the message immediately and
  // let Remote use its own internal sync waiting mechanism.
  if (task_runner_->RunsTasksInCurrentSequence()) {
    ForwardMessageWithResponder(
        std::move(message),
        InterfaceEndpointClient::SyncSendMode::kAllowSyncWait,
        std::make_unique<ForwardSameThreadResponder>(this,
                                                     std::move(responder)));
    return;
  }

  // If the Remote is bound on another sequence, post the call.
  const bool allow_interrupt =
      SyncCallRestrictions::AreSyncCallInterruptsEnabled() &&
      !message.has_flag(Message::kFlagNoInterrupt);
  auto response = base::MakeRefCounted<SyncResponseInfo>();
  auto response_signaler = std::make_unique<SyncResponseSignaler>(response);
  task_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(
          &ThreadSafeInterfaceEndpointClientProxy::ForwardMessageWithResponder,
          this, std::move(message),
          InterfaceEndpointClient::SyncSendMode::kForceAsync,
          std::move(response_signaler)));

  // Save the pending SyncResponseInfo so that if the sync call deletes
  // |this|, we can signal the completion of the call to return from
  // SyncWatch().
  auto sync_calls = sync_calls_;
  {
    base::AutoLock l(sync_calls->lock);
    sync_calls->pending_responses.push_back(response.get());
  }

  SyncCallRestrictions::AssertSyncCallAllowed();

  if (allow_interrupt) {
    // In the common case where interrupts are allowed, we watch cooperatively
    // with other potential endpoints on the same thread.
    bool signaled = false;
    auto set_flag = [](bool* flag) { *flag = true; };
    SyncEventWatcher watcher(&response->event,
                             base::BindRepeating(set_flag, &signaled));
    const bool* stop_flags[] = {&signaled};
    watcher.SyncWatch(stop_flags);
  } else {
    // Else we can wait on the event directly. It will only signal after our
    // reply has been processed or cancelled.
    response->event.Wait();
  }

  {
    base::AutoLock l(sync_calls->lock);
    std::erase(sync_calls->pending_responses, response.get());
  }

  if (response->received) {
    std::ignore = responder->Accept(&response->message);
  }
}

struct InterfaceEndpointClient::PeerIdleTracking {
  base::TimeDelta timeout;
  ConnectionGroupRef group;
  base::OneShotTimer timer;
};

InterfaceEndpointClient::InterfaceEndpointClient(
    ScopedInterfaceEndpointHandle handle,
    MessageReceiverWithResponderStatus* receiver,
    std::unique_ptr<MessageReceiver> payload_validator,
    base::span<const uint32_t> sync_method_ordinals,
    scoped_refptr<base::SequencedTaskRunner> task_runner,
    uint32_t interface_version,
    const char* interface_name,
    MessageToMethodInfoCallback method_info_callback,
    MessageToMethodNameCallback method_name_callback)
    : sync_method_ordinals_(sync_method_ordinals),
      handle_(std::move(handle)),
      incoming_receiver_(receiver),
      dispatcher_(&thunk_),
      task_runner_(std::move(task_runner)),
      control_message_handler_(this, interface_version),
      interface_name_(interface_name),
      method_info_callback_(method_info_callback),
      method_name_callback_(method_name_callback) {
  DCHECK(interface_name_);
  DCHECK(handle_.is_valid());
  sequence_checker_.DetachFromSequence();

  // TODO(yzshen): the way to use validator (or message filter in general)
  // directly is a little awkward.
  if (payload_validator) {
    dispatcher_.SetValidator(std::move(payload_validator));
  }

  if (handle_.pending_association()) {
    if (task_runner_->RunsTasksInCurrentSequence()) {
      handle_.SetAssociationEventHandler(
          base::BindOnce(&InterfaceEndpointClient::OnAssociationEvent,
                         base::Unretained(this)));
    } else {
      handle_.SetAssociationEventHandler(base::BindPostTask(
          task_runner_,
          base::BindOnce(&InterfaceEndpointClient::OnAssociationEvent,
                         weak_ptr_factory_.GetWeakPtr())));
    }
  } else {
    InitControllerIfNecessary();
  }
}

InterfaceEndpointClient::~InterfaceEndpointClient() {
  CHECK(sequence_checker_.CalledOnValidSequence());
  if (controller_) {
    handle_.group_controller()->DetachEndpointClient(handle_);
  }
}

AssociatedGroup* InterfaceEndpointClient::associated_group() {
  if (!associated_group_) {
    associated_group_ = std::make_unique<AssociatedGroup>(handle_);
  }
  return associated_group_.get();
}

scoped_refptr<ThreadSafeProxy> InterfaceEndpointClient::CreateThreadSafeProxy(
    scoped_refptr<ThreadSafeProxy::Target> target,
    const base::Location& location) {
  return base::MakeRefCounted<ThreadSafeInterfaceEndpointClientProxy>(
      weak_ptr_factory_.GetWeakPtr(), std::move(target), *associated_group_,
      task_runner_, location);
}

ScopedInterfaceEndpointHandle InterfaceEndpointClient::PassHandle() {
  CHECK(sequence_checker_.CalledOnValidSequence());
  DCHECK(!has_pending_responders());

  if (!handle_.is_valid()) {
    return ScopedInterfaceEndpointHandle();
  }

  handle_.SetAssociationEventHandler(
      ScopedInterfaceEndpointHandle::AssociationEventCallback());

  if (controller_) {
    controller_ = nullptr;
    handle_.group_controller()->DetachEndpointClient(handle_);
  }

  return std::move(handle_);
}

void InterfaceEndpointClient::SetFilter(std::unique_ptr<MessageFilter> filter) {
  dispatcher_.SetFilter(std::move(filter));
}

void InterfaceEndpointClient::RaiseError() {
  CHECK(sequence_checker_.CalledOnValidSequence());

  if (!handle_.pending_association()) {
    handle_.group_controller()->RaiseError();
  }
}

void InterfaceEndpointClient::CloseWithReason(uint32_t custom_reason,
                                              std::string_view description) {
  CHECK(sequence_checker_.CalledOnValidSequence());

  auto handle = PassHandle();
  handle.ResetWithReason(custom_reason, description);
}

bool InterfaceEndpointClient::PrefersSerializedMessages() {
  auto* controller = handle_.group_controller();
  return controller && controller->PrefersSerializedMessages();
}

void InterfaceEndpointClient::SendControlMessage(Message* message) {
  SendMessage(message, true /* is_control_message */);
}

void InterfaceEndpointClient::SendControlMessageWithResponder(
    Message* message,
    std::unique_ptr<MessageReceiver> responder) {
  SendMessageWithResponder(message, true /* is_control_message */,
                           SyncSendMode::kAllowSyncWait, std::move(responder));
}

bool InterfaceEndpointClient::Accept(Message* message) {
  return SendMessage(message, false /* is_control_message */);
}

bool InterfaceEndpointClient::AcceptWithResponder(
    Message* message,
    std::unique_ptr<MessageReceiver> responder) {
  return SendMessageWithResponder(message, false /* is_control_message */,
                                  SyncSendMode::kAllowSyncWait,
                                  std::move(responder));
}

bool InterfaceEndpointClient::SendMessage(Message* message,
                                          bool is_control_message) {
  CHECK(sequence_checker_.CalledOnValidSequence());
  DCHECK(!message->has_flag(Message::kFlagExpectsResponse));

  CHECK(!handle_.pending_association())
      << "Cannot send a message when the endpoint hasn't been associated with "
         "a message pipe. This failure typically happens when attempting to "
         "make a call with an AssociatedRemote before one of the endpoints "
         "(either the AssociatedRemote itself or its entangled "
         "AssociatedReceiver) is sent over a Remote/Receiver pair or an "
         "already-established AssociatedRemote/AssociatedReceiver pair.";

  // This has to been done even if connection error has occurred. For example,
  // the message contains a pending associated request. The user may try to use
  // the corresponding associated interface pointer after sending this message.
  // That associated interface pointer has to join an associated group in order
  // to work properly.
  message->SerializeHandles(handle_.group_controller());

  if (encountered_error_) {
    message->NotifyPeerClosureForSerializedHandles(handle_.group_controller());
    return false;
  }

  InitControllerIfNecessary();

#if DCHECK_IS_ON()
  // TODO(crbug.com/40507817): Send |next_call_location_| in a control
  // message before calling |SendMessage()| below.
#endif

  message->set_heap_profiler_tag(interface_name_);
  if (!controller_->SendMessage(message)) {
    message->NotifyPeerClosureForSerializedHandles(handle_.group_controller());
    return false;
  }

  if (!is_control_message && idle_handler_) {
    ++num_unacked_messages_;
  }

  return true;
}

bool InterfaceEndpointClient::SendMessageWithResponder(
    Message* message,
    bool is_control_message,
    SyncSendMode sync_send_mode,
    std::unique_ptr<MessageReceiver> responder) {
  CHECK(sequence_checker_.CalledOnValidSequence());
  DCHECK(message->has_flag(Message::kFlagExpectsResponse));
  DCHECK(!handle_.pending_association());

  // Please see comments in Accept().
  message->SerializeHandles(handle_.group_controller());

  if (encountered_error_) {
    message->NotifyPeerClosureForSerializedHandles(handle_.group_controller());
    return false;
  }

  InitControllerIfNecessary();

  // Reserve 0 in case we want it to convey special meaning in the future.
  uint64_t request_id = next_request_id_++;
  if (request_id == 0) {
    request_id = next_request_id_++;
  }

  message->set_request_id(request_id);
  message->set_heap_profiler_tag(interface_name_);

#if DCHECK_IS_ON()
  // TODO(crbug.com/40507817): Send |next_call_location_| in a control
  // message before calling |SendMessage()| below.
#endif

  const uint32_t message_name = message->name();
  const bool is_sync = message->has_flag(Message::kFlagIsSync);
  const bool exclusive_wait =
      message->has_flag(Message::kFlagNoInterrupt) ||
      !SyncCallRestrictions::AreSyncCallInterruptsEnabled();
  if (!controller_->SendMessage(message)) {
    message->NotifyPeerClosureForSerializedHandles(handle_.group_controller());
    return false;
  }

  if (!is_control_message && idle_handler_) {
    ++num_unacked_messages_;
  }

  if (is_sync && sync_send_mode != SyncSendMode::kForceAsync) {
    WaitForSyncReply(request_id, message_name, exclusive_wait, *responder);
    return true;
  }

  if (!async_replies_) {
    async_replies_ = std::make_unique<AsyncReplies>();
  }
  async_replies_->Add(request_id, {message_name, is_sync, std::move(responder)});
  if (is_sync) {
    // Publish cancellation only after the callback can be removed. Avoid
    // nesting the router lock and our reply lock in the send direction.
    controller_->RegisterExternalSyncWaiter(request_id);
  }
  return true;
}

void InterfaceEndpointClient::WaitForSyncReply(uint64_t request_id,
                                                uint32_t message_name,
                                                bool exclusive,
                                                MessageReceiver& responder) {
  SyncCallRestrictions::AssertSyncCallAllowed();
  SyncWait wait{request_id, message_name, sync_wait_, false, {}};
  sync_wait_ = &wait;
  auto weak_self = weak_ptr_factory_.GetWeakPtr();
  if (exclusive) {
    controller_->SyncWatchExclusive(request_id);
  } else {
    controller_->SyncWatch(wait.received);
  }
  if (!weak_self) {
    return;
  }
  DCHECK_EQ(sync_wait_, &wait);
  sync_wait_ = wait.outer;
  if (wait.received) {
    // Responder dispatch may delete this endpoint.
    std::ignore = responder.Accept(&wait.response);
  } else {
    DVLOG(1) << "Mojo sync call returned without a response.";
  }
}

bool InterfaceEndpointClient::HandleIncomingMessage(Message* message) {
  CHECK(sequence_checker_.CalledOnValidSequence());

  // Accept() may invalidate `this` and `message` so we need to copy the
  // members we need for logging in case of an error.
  const char* interface_name = interface_name_;
  uint32_t name = message->name();
  if (!dispatcher_.Accept(message)) {
    LOG(ERROR) << "Message " << name << " rejected by interface "
               << interface_name;
    return false;
  }

  return true;
}

void InterfaceEndpointClient::NotifyError(
    const std::optional<DisconnectReason>& reason,
    MojoResult error_result) {
  TRACE_EVENT("toplevel", "Closed mojo endpoint",
              [&](perfetto::EventContext& ctx) {
                auto* info = ctx.event()->set_chrome_mojo_event_info();
                info->set_mojo_interface_tag(interface_name_);
              });

  CHECK(sequence_checker_.CalledOnValidSequence());

  if (encountered_error_) {
    return;
  }
  encountered_error_ = true;

  DEBUG_ALIAS_FOR_CSTR(interface_name, interface_name_, 256);

  // A pending callback can own this endpoint. Destroy the drained replies
  // after the disconnect handler and outside the reply lock.
  AsyncReplies::Map responders;
  if (async_replies_) {
    async_replies_->Drain(responders);
  }

  auto handler = std::move(error_handler_);
  control_message_proxy_.OnConnectionError();
  if (auto* simple = std::get_if<base::OnceClosure>(&handler)) {
    if (*simple) {
      std::move(*simple).Run();
    }
  } else if (auto* with_reason =
                 std::get_if<ConnectionErrorWithReasonCallback>(&handler)) {
    if (*with_reason) {
      if (reason) {
        std::move(*with_reason).Run(reason->custom_reason, reason->description);
      } else {
        std::move(*with_reason).Run(0, std::string());
      }
    }
  } else {
    auto& with_result =
        std::get<ConnectionErrorWithReasonAndResultCallback>(handler);
    if (with_result) {
      if (reason) {
        std::move(with_result).Run(reason->custom_reason, reason->description,
                                   error_result);
      } else {
        std::move(with_result).Run(0, std::string(), error_result);
      }
    }
  }
}

void InterfaceEndpointClient::QueryVersion(
    base::OnceCallback<void(uint32_t)> callback) {
  control_message_proxy_.QueryVersion(std::move(callback));
}

void InterfaceEndpointClient::RequireVersion(uint32_t version) {
  control_message_proxy_.RequireVersion(version);
}

void InterfaceEndpointClient::FlushForTesting() {
  control_message_proxy_.FlushForTesting();
}

void InterfaceEndpointClient::FlushAsyncForTesting(base::OnceClosure callback) {
  control_message_proxy_.FlushAsyncForTesting(std::move(callback));
}

void InterfaceEndpointClient::SetIdleHandler(base::TimeDelta timeout,
                                             base::RepeatingClosure handler) {
  // We allow for idle handler replacement and changing the timeout duration.
  control_message_proxy_.EnableIdleTracking(timeout);
  idle_handler_ = std::move(handler);
}

void InterfaceEndpointClient::SetIdleTrackingEnabledCallback(
    IdleTrackingEnabledCallback callback) {
  idle_tracking_enabled_callback_ = std::move(callback);
}

bool InterfaceEndpointClient::AcceptEnableIdleTracking(
    base::TimeDelta timeout) {
  // If this is the first time EnableIdleTracking was received, set up the
  // ConnectionGroup and give a ref to our owner.
  if (idle_tracking_enabled_callback_) {
    peer_idle_ = std::make_unique<PeerIdleTracking>();
    peer_idle_->timeout = timeout;
    peer_idle_->group = ConnectionGroup::Create(
        base::BindRepeating(&InterfaceEndpointClient::MaybeStartIdleTimer,
                            weak_ptr_factory_.GetWeakPtr()),
        task_runner_);
    std::move(idle_tracking_enabled_callback_)
        .Run(peer_idle_->group.WeakCopy());
  } else if (peer_idle_) {
    peer_idle_->timeout = timeout;
  }
  return true;
}

bool InterfaceEndpointClient::AcceptMessageAck() {
  if (!idle_handler_ || num_unacked_messages_ == 0) {
    return false;
  }

  --num_unacked_messages_;
  return true;
}

bool InterfaceEndpointClient::AcceptNotifyIdle() {
  if (!idle_handler_) {
    return false;
  }

  // We have outstanding unacked messages, so quietly ignore this NotifyIdle.
  if (num_unacked_messages_ > 0) {
    return true;
  }

  // With no outstanding unacked messages, a NotifyIdle received implies that
  // the peer really is idle. We can invoke our idle handler.
  idle_handler_.Run();
  return true;
}

void InterfaceEndpointClient::MaybeStartIdleTimer() {
  if (peer_idle_->group.HasZeroRefs()) {
    peer_idle_->timer.Start(
        FROM_HERE, peer_idle_->timeout,
        base::BindOnce(&InterfaceEndpointClient::MaybeSendNotifyIdle,
                       base::Unretained(this)));
  } else {
    peer_idle_->timer.Stop();
  }
}

void InterfaceEndpointClient::MaybeSendNotifyIdle() {
  if (peer_idle_->group.HasZeroRefs()) {
    control_message_proxy_.NotifyIdle();
  }
}

void InterfaceEndpointClient::ResetFromAnotherSequenceUnsafe() {
  sequence_checker_.DetachFromSequence();

  if (controller_) {
    controller_ = nullptr;
    handle_.group_controller()->DetachEndpointClient(handle_);
  }

  handle_.reset();
}

void InterfaceEndpointClient::ForgetAsyncRequest(uint64_t request_id) {
  // The router only registers external waiters after Add(). Release the
  // callback after Take() drops the reply lock.
  std::ignore = async_replies_->Take(request_id);
}

void InterfaceEndpointClient::InitControllerIfNecessary() {
  if (controller_ || handle_.pending_association()) {
    return;
  }

  controller_ = handle_.group_controller()->AttachEndpointClient(handle_, this,
                                                                 task_runner_);
  if (!sync_method_ordinals_.empty() &&
      task_runner_->RunsTasksInCurrentSequence()) {
    controller_->AllowWokenUpBySyncWatchOnSameThread();
  }
}

void InterfaceEndpointClient::OnAssociationEvent(
    ScopedInterfaceEndpointHandle::AssociationEvent event) {
  if (event == ScopedInterfaceEndpointHandle::ASSOCIATED) {
    InitControllerIfNecessary();
  } else if (event ==
             ScopedInterfaceEndpointHandle::PEER_CLOSED_BEFORE_ASSOCIATION) {
    task_runner_->PostTask(FROM_HERE,
                           base::BindOnce(&InterfaceEndpointClient::NotifyError,
                                          weak_ptr_factory_.GetWeakPtr(),
                                          handle_.disconnect_reason(),
                                          MOJO_RESULT_OK));
  }
}

bool InterfaceEndpointClient::HandleValidatedMessage(Message* message) {
  TRACE_EVENT(
      "toplevel,mojom", perfetto::StaticString{method_name_callback_(*message)},
      [&](perfetto::EventContext& ctx) {
        auto* info = ctx.event()->set_chrome_mojo_event_info();
#if BUILDFLAG(IS_ANDROID) && defined(ARCH_CPU_ARM64)
        // ARM64 Android - set the interface tag unconditionally.
        // TODO(kraskevich): Remove this special case once we're
        // fully confident in crrev.com/c/3763052.
        info->set_mojo_interface_tag(interface_name_);
#else
        // Generate mojo interface tag only for local traces.
        //
        // This saves trace buffer space for field traces. The
        // interface tag can be extracted from the interface method
        // after symbolization.
        //
        // For local traces, this produces a raw string so that the
        // trace doesn't require symbolization to be useful.
        if (!ctx.ShouldFilterDebugAnnotations()) {
          info->set_mojo_interface_tag(interface_name_);
        }
#endif  // BUILDFLAG(IS_ANDROID) && defined(ARCH_CPU_ARM64)
        const auto method_info = method_info_callback_(*message);
        if (method_info) {
          info->set_ipc_hash((*method_info)());
          const auto method_address = reinterpret_cast<uintptr_t>(method_info);
          const std::optional<size_t> location_iid =
              base::trace_event::InternedUnsymbolizedSourceLocation::Get(
                  &ctx, method_address);
          if (location_iid) {
            info->set_mojo_interface_method_iid(*location_iid);
          }
        }

        info->set_payload_size(message->payload_num_bytes());
        info->set_data_num_bytes(message->data_num_bytes());

        static const uint8_t* flow_enabled =
            TRACE_EVENT_API_GET_CATEGORY_GROUP_ENABLED(
                "toplevel.flow,mojom.flow");
        if (!*flow_enabled)
          return;

        perfetto::Flow::Global(message->GetTraceId())(ctx);
      });

  DCHECK_EQ(handle_.id(), message->interface_id());

  int64_t creation_timeticks_us = message->creation_timeticks_us();
  if (creation_timeticks_us > 0) {
    if (!g_end_to_end_metric) {
      SetThreadNameSuffixForMetrics("Default");
    }
    base::TimeTicks creation_timeticks =
        base::TimeTicks() + base::Microseconds(creation_timeticks_us);
    base::TimeDelta end_to_end_duration =
        base::TimeTicks::Now() - creation_timeticks;
    g_end_to_end_metric->AddTimeMicrosecondsGranularity(end_to_end_duration);
  }

  // Sync messages can be sent and received at arbitrary points in time and we
  // should not associate them with the top-level scheduler task.
  if (!message->has_flag(Message::kFlagIsSync)) {
    const auto method_info = method_info_callback_(*message);
    base::TaskAnnotator::OnIPCReceived(
        interface_name_, method_info,
        message->has_flag(Message::kFlagIsResponse));
  }

  if (encountered_error_) {
    // This message is received after error has been encountered. For associated
    // interfaces, this means the remote side sends a
    // PeerAssociatedEndpointClosed event but continues to send more messages
    // for the same interface. Close the pipe because this shouldn't happen.
    DVLOG(1) << "A message is received for an interface after it has been "
             << "disconnected. Closing the pipe.";
    return false;
  }

  auto weak_self = weak_ptr_factory_.GetWeakPtr();
  bool accepted_interface_message = false;
  bool has_response = false;
  if (message->has_flag(Message::kFlagExpectsResponse)) {
    has_response = true;
    auto responder = std::make_unique<ResponderThunk>(
        weak_ptr_factory_.GetWeakPtr(), task_runner_);
    if (mojo::internal::ControlMessageHandler::IsControlMessage(message)) {
      return control_message_handler_.AcceptWithResponder(message,
                                                          std::move(responder));
    } else {
      if (peer_idle_) {
        responder->set_connection_group(peer_idle_->group);
      }
      accepted_interface_message = incoming_receiver_->AcceptWithResponder(
          message, std::move(responder));
    }
  } else if (message->has_flag(Message::kFlagIsResponse)) {
    uint64_t request_id = message->request_id();

    const bool is_sync = message->has_flag(Message::kFlagIsSync);
    if (is_sync) {
      for (SyncWait* wait = sync_wait_; wait; wait = wait->outer) {
        if (wait->request_id != request_id) {
          continue;
        }
        if (wait->received || message->name() != wait->message_name) {
          return false;
        }
        wait->response = std::move(*message);
        wait->received = true;
        return true;
      }
    }

    if (!async_replies_) {
      return false;
    }
    auto pending_response = async_replies_->Take(request_id);
    if (!pending_response || pending_response->is_sync != is_sync ||
        message->name() != pending_response->message_name) {
      return false;
    }

    internal::MessageDispatchContext dispatch_context(message);
    return pending_response->responder->Accept(message);
  } else {
    if (mojo::internal::ControlMessageHandler::IsControlMessage(message)) {
      return control_message_handler_.Accept(message);
    }

    accepted_interface_message = incoming_receiver_->Accept(message);
  }

  if (weak_self && accepted_interface_message && peer_idle_) {
    control_message_proxy_.SendMessageAck();
    if (!has_response) {
      MaybeStartIdleTimer();
    }
  }

  return accepted_interface_message;
}

// static
void InterfaceEndpointClient::SetThreadNameSuffixForMetrics(
    std::string thread_name) {
  g_end_to_end_metric = base::Histogram::FactoryMicrosecondsTimeGet(
      "Mojo.EndToEndLatencyUs." + thread_name, base::Microseconds(1),
      base::Seconds(1), 100, base::HistogramBase::kUmaTargetedHistogramFlag);
}

}  // namespace mojo

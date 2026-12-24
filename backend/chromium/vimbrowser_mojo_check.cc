// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Run via scripts/test-engine-mojo.sh. This uses the shipping Mojo
// implementation and a real local message loop, without Chromium's standalone
// test runner.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "base/at_exit.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/command_line.h"
#include "base/compiler_specific.h"
#include "base/containers/flat_map.h"
#include "base/containers/span.h"
#include "base/dcheck_is_on.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/run_loop.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/single_thread_task_executor.h"
#include "base/threading/thread.h"
#include "base/time/time.h"
#include "base/types/expected.h"
#include "mojo/core/embedder/embedder.h"
#include "mojo/public/c/system/functions.h"
#include "mojo/public/c/system/trap.h"
#include "mojo/public/cpp/bindings/async_flusher.h"
#include "mojo/public/cpp/bindings/lib/generated_code_util.h"
#include "mojo/public/cpp/bindings/lib/validation_context.h"
#include "mojo/public/cpp/bindings/lib/validation_errors.h"
#include "mojo/public/cpp/bindings/message.h"
#include "mojo/public/cpp/bindings/pending_flush.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "mojo/public/cpp/bindings/shared_remote.h"
#include "mojo/public/cpp/bindings/sync_call_restrictions.h"
#include "mojo/public/cpp/system/functions.h"
#include "mojo/public/cpp/system/message_pipe.h"
#include "vimbrowser_tests/probe.test-mojom-shared-message-ids.h"
#include "vimbrowser_tests/probe.test-mojom.h"

namespace {

constexpr size_t kTriggers = 64;
MojoHandle trap = MOJO_HANDLE_INVALID;
std::atomic<bool> dispatching{false};
std::array<size_t, kTriggers> visits{};
size_t next = 0;
bool recursive = false;

void OnEvent(const MojoTrapEvent* event) {
  CHECK(!dispatching.exchange(true));
  const uintptr_t token = event->trigger_context;
  CHECK(event->result == MOJO_RESULT_CANCELLED);
  CHECK(token >= 1 && token <= kTriggers);
  CHECK(++visits[token - 1] == 1);
  if (recursive) {
    CHECK(token == ++next);
    // Nest a second cancellation, then grow the queue while its first
    // queued event is being delivered. The current argument must stay valid.
    if (token == 1) {
      CHECK(MojoRemoveTrigger(trap, 2, nullptr) == MOJO_RESULT_OK);
    } else if (token == 2) {
      for (size_t i = 3; i <= kTriggers; ++i) {
        CHECK(MojoRemoveTrigger(trap, i, nullptr) == MOJO_RESULT_OK);
      }
    }
    CHECK(event->trigger_context == token);
  }
  dispatching.store(false);
}

void CheckCancellations(bool nested) {
  recursive = nested;
  visits.fill(0);
  next = 0;
  CHECK(MojoCreateTrap(OnEvent, nullptr, &trap) == MOJO_RESULT_OK);
  std::array<mojo::MessagePipe, kTriggers> pipes;
  for (size_t i = 0; i < pipes.size(); ++i) {
    CHECK(MojoAddTrigger(trap, pipes[i].handle0.get().value(),
                         MOJO_HANDLE_SIGNAL_READABLE,
                         MOJO_TRIGGER_CONDITION_SIGNALS_SATISFIED, i + 1,
                         nullptr) == MOJO_RESULT_OK);
  }
  CHECK(MojoArmTrap(trap, nullptr, nullptr, nullptr) == MOJO_RESULT_OK);
  if (nested) {
    CHECK(MojoRemoveTrigger(trap, 1, nullptr) == MOJO_RESULT_OK);
  } else {
    constexpr size_t kThreads = 4;
    std::atomic<size_t> ready{0};
    base::WaitableEvent start;
    std::array<std::thread, kThreads> tasks;
    for (size_t worker = 0; worker < kThreads; ++worker) {
      tasks[worker] = std::thread([worker, &ready, &start] {
        if (++ready == kThreads) {
          start.Signal();
        }
        start.Wait();
        for (size_t i = worker; i < kTriggers; i += kThreads) {
          CHECK(MojoRemoveTrigger(trap, i + 1, nullptr) == MOJO_RESULT_OK);
        }
      });
    }
    for (auto& task : tasks) {
      task.join();
    }
  }
  CHECK(MojoClose(trap) == MOJO_RESULT_OK);
  for (size_t count : visits) {
    CHECK(count == 1);
  }
}

using Probe = vimbrowser::mojom::Probe;
constexpr uint32_t kBatch = 4;
constexpr uint32_t kBatchStart = 100000;
class Sink final : public Probe {
 public:
  void Send(const std::string& name,
            mojo::ScopedMessagePipeHandle attachment) override {
    CHECK(attachment.is_valid());
    seen.push_back(name);
  }

  void Echo(uint32_t value, EchoCallback reply) override {
    if (self_owned && value == UINT32_MAX) {
      // Simulate a peer going away while the calling thread is blocked.
      self_owned->Close();
      return;
    }
    if (self_owned && value >= kBatchStart) {
      replies.push_back(base::BindOnce(std::move(reply), value));
      if (replies.size() == kBatch) {
        while (!replies.empty()) {
          auto next = std::move(replies.back());
          replies.pop_back();
          std::move(next).Run();
        }
      }
      return;
    }
    if (reply_first) {
      std::move(reply).Run(value);
    }
    if (on_echo) {
      on_echo.Run(value);
    }
    if (reply) {
      std::move(reply).Run(value);
    }
  }

  void Delay(uint32_t value, DelayCallback reply) override {
    replies.push_back(base::BindOnce(std::move(reply), value));
  }

  mojo::SelfOwnedReceiverRef<Probe> self_owned;
  bool reply_first = false;
  base::RepeatingCallback<void(uint32_t)> on_echo;
  std::vector<base::OnceClosure> replies;
  std::vector<std::string> seen;
};

void CheckReplies() {
  mojo::ScopedAllowSyncCallForTesting allow_sync;
  Sink target;
  mojo::Remote<Probe> remote;
  mojo::Receiver<Probe> receiver(&target, remote.BindNewPipeAndPassReceiver());

  // Deliver responses in the opposite order to their requests.
  std::vector<uint32_t> received;
  for (uint32_t i = 0; i < 128; ++i) {
    remote->Delay(i, base::BindOnce(
                         [](std::vector<uint32_t>* out, uint32_t expected,
                            uint32_t value) {
                           CHECK_EQ(expected, value);
                           out->push_back(value);
                         },
                         base::Unretained(&received), i));
  }
  base::RunLoop().RunUntilIdle();
  CHECK_EQ(target.replies.size(), 128u);
  while (!target.replies.empty()) {
    std::move(target.replies.back()).Run();
    target.replies.pop_back();
  }
  base::RunLoop().RunUntilIdle();
  CHECK_EQ(received.size(), 128u);
  CHECK_EQ(received.front(), 127u);
  CHECK_EQ(received.back(), 0u);

  // Each handler opens a nested synchronous wait on the same endpoint.
  target.on_echo = base::BindRepeating(
      [](mojo::Remote<Probe>* caller, uint32_t value) {
        if (value == 0)
          return;
        uint32_t nested = 0;
        CHECK((*caller)->Echo(value - 1, &nested));
        CHECK_EQ(value - 1, nested);
      },
      base::Unretained(&remote));
  uint32_t result = 0;
  CHECK(remote->Echo(9, &result));
  CHECK_EQ(result, 9u);
  // Reply to the outermost request first. The nested SyncWatch has to
  // deliver older replies to the right waiter without unwinding early.
  target.reply_first = true;
  CHECK(remote->Echo(13, &result));
  CHECK_EQ(result, 13u);
  target.on_echo.Reset();

  // Closing the receiver should release callbacks for unanswered requests,
  // even when the disconnect handler destroys their original endpoint.
  auto owner = std::make_shared<int>(0);
  std::weak_ptr<int> observer = owner;
  remote->Delay(9, base::BindOnce(
                       [](std::shared_ptr<int>, uint32_t) { CHECK(false); },
                       std::move(owner)));
  base::RunLoop().RunUntilIdle();
  CHECK(!observer.expired());
  CHECK_EQ(target.replies.size(), 1u);

  // Replacing a disconnect handler must destroy the previous callback. A
  // callback can reset the remote, including the endpoint dispatching it.
  remote.set_disconnect_handler(base::BindOnce([] { CHECK(false); }));
  base::RunLoop loop;
  remote.set_disconnect_with_reason_handler(base::BindOnce(
      [](mojo::Remote<Probe>* caller, base::OnceClosure quit, uint32_t code,
         const std::string& reason) {
        CHECK_EQ(code, 42u);
        CHECK_EQ(reason, "test");
        caller->reset();
        std::move(quit).Run();
      },
      base::Unretained(&remote), loop.QuitClosure()));
  receiver.ResetWithReason(42, "test");
  loop.Run();
  CHECK(observer.expired());
  std::move(target.replies.back()).Run();
  target.replies.clear();
  base::RunLoop().RunUntilIdle();

  receiver.Bind(remote.BindNewPipeAndPassReceiver());
  base::RunLoop final_disconnect;
  remote.set_disconnect_with_reason_and_result_handler(base::BindOnce(
      [](base::OnceClosure quit, uint32_t code, const std::string& reason,
         MojoResult) {
        CHECK_EQ(code, 0u);
        CHECK(reason.empty());
        std::move(quit).Run();
      },
      final_disconnect.QuitClosure()));
  receiver.reset();
  final_disconnect.Run();
}

void CheckSharedRemote() {
  // A calling thread blocks for a normal sync response, but SharedRemote's
  // binding sequence records and processes it as an asynchronous response.
  mojo::ScopedAllowSyncCallForTesting allow_sync;
  base::Thread service("echo");
  base::Thread binding("binding");
  CHECK(service.Start());
  CHECK(binding.Start());
  mojo::PendingRemote<Probe> client;
  service.task_runner()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](mojo::PendingReceiver<Probe> receiver) {
                       auto sink = std::make_unique<Sink>();
                       auto* impl = sink.get();
                       impl->self_owned = mojo::MakeSelfOwnedReceiver(
                           std::move(sink), std::move(receiver));
                     },
                     client.InitWithNewPipeAndPassReceiver()));
  mojo::SharedRemote<Probe> remote(std::move(client), binding.task_runner());
  uint32_t result = 0;
  for (uint32_t i = 1; i <= 100; ++i) {
    CHECK(remote->Echo(i, &result));
    CHECK_EQ(result, i);
  }
  // All four sync callers must arrive before the first response. Their
  // binding thread receives replies in reverse order on the same pipe.
  std::array<std::thread, kBatch> callers;
  for (uint32_t i = 0; i < kBatch; ++i) {
    callers[i] = std::thread([caller = remote, i] {
      base::SingleThreadTaskExecutor executor;
      mojo::ScopedAllowSyncCallForTesting allow;
      for (uint32_t round = 0; round < 50; ++round) {
        uint32_t value = kBatchStart + round * kBatch + i;
        uint32_t response = 0;
        CHECK(caller->Echo(value, &response));
        CHECK_EQ(response, value);
      }
    });
  }
  for (auto& caller : callers) {
    caller.join();
  }
  CHECK(!remote->Echo(UINT32_MAX, &result));
  remote.reset();
  binding.Stop();
  service.Stop();
}

void CheckDescriptions() {
  using Context = mojo::internal::ValidationContext;
  std::array<uint8_t, 8> data{};
  auto describe = [&data](const char* name, Context::ValidatorType type) {
    return Context(data.data(), data.size(), 0, 0, nullptr, name, 0, type)
        .GetFullDescription();
  };
  CHECK_EQ(describe("x.y", Context::kRequestValidator), "x.y");
  CHECK_EQ(describe("x.y", Context::kResponseValidator), "x.y response");
  CHECK_EQ(describe("x.y", Context::kMessageHeaderValidator),
           "x.yMessageHeaderValidator");
  CHECK_EQ(describe("x.y", Context::kPrimaryPipeValidator),
           "x.y [primary] PipeControlMessageHandler");
}

void CheckFlushAndIdle() {
  Sink target;
  mojo::Remote<Probe> a;
  mojo::Remote<Probe> b;
  mojo::Receiver<Probe> first(&target, a.BindNewPipeAndPassReceiver());
  mojo::Receiver<Probe> second(&target, b.BindNewPipeAndPassReceiver());
  auto send = [](auto& remote, const char* name) {
    mojo::MessagePipe pipe;
    remote->Send(name, std::move(pipe.handle0));
  };
  mojo::AsyncFlusher flusher;
  b.PauseReceiverUntilFlushCompletes(mojo::PendingFlush(&flusher));
  send(b, "second");
  base::RunLoop().RunUntilIdle();
  CHECK(target.seen.empty());
  send(a, "first");
  a.FlushAsyncWithFlusher(std::move(flusher));
  base::RunLoop().RunUntilIdle();
  CHECK(target.seen == std::vector<std::string>({"first", "second"}));

  // Enable tracking before any interface messages on this pipe, then
  // change its timeout without recreating the peer's connection group.
  second.reset();
  b.reset();
  second.Bind(b.BindNewPipeAndPassReceiver());
  for (int i = 0; i < 2; ++i) {
    base::RunLoop idle;
    b.set_idle_handler(base::Milliseconds(i + 1), idle.QuitClosure());
    send(b, "work");
    idle.Run();
    CHECK(target.seen.size() == 3u + i);
    CHECK(target.seen.back() == "work");
  }

  base::RunLoop disconnected;
  b.set_disconnect_handler(disconnected.QuitClosure());
  second.reset();
  disconnected.Run();
}

using OneWay = vimbrowser::mojom::OneWay;
using Sparse = vimbrowser::mojom::Sparse;
using ProbeId = vimbrowser::mojom::messages::Probe;
using SparseId = vimbrowser::mojom::messages::Sparse;
using Errors = std::vector<mojo::internal::ValidationError>;
constexpr uint32_t kRequest = 0;
constexpr uint32_t kCall = mojo::Message::kFlagExpectsResponse;
constexpr uint32_t kReply = mojo::Message::kFlagIsResponse;

// Records validation errors in place of the default bad message report.
class ErrorLog {
 public:
  ErrorLog() {
    mojo::internal::SetValidationErrorCallbackForTesting(&callback_);
  }
  ErrorLog(const ErrorLog&) = delete;
  ErrorLog& operator=(const ErrorLog&) = delete;
  ~ErrorLog() { mojo::internal::SetValidationErrorCallbackForTesting(nullptr); }

  Errors Take() { return std::exchange(errors_, {}); }

 private:
  Errors errors_;
  base::RepeatingCallback<void(mojo::internal::ValidationError)> callback_ =
      base::BindRepeating(
          [](Errors* errors, mojo::internal::ValidationError error) {
            errors->push_back(error);
          },
          base::Unretained(&errors_));
};

// `words` is the raw payload. A struct starts with its size and version.
mojo::Message Raw(uint32_t name,
                  uint32_t flags,
                  std::initializer_list<uint32_t> words) {
  mojo::Message message(name, flags, 0, 0, nullptr);
  if (words.size()) {
    std::copy(words.begin(), words.end(),
              static_cast<uint32_t*>(message.payload_buffer()->AllocateAndGet(
                  words.size() * sizeof(uint32_t))));
  }
  return message;
}

void CheckValidators() {
  using mojo::internal::ValidateRequest;
  using mojo::internal::ValidateResponse;
  ErrorLog log;
  constexpr uint32_t kEcho = std::to_underlying(ProbeId::kEcho);
  constexpr uint32_t kSend = std::to_underlying(ProbeId::kSend);
  constexpr uint32_t kSparseNotify = std::to_underlying(SparseId::kNotify);
  auto accepts = [&log](bool (*validate)(const mojo::internal::InterfaceInfo&,
                                         mojo::Message*),
                        const mojo::internal::InterfaceInfo& info,
                        mojo::Message message) {
    CHECK(validate(info, &message));
    CHECK(log.Take().empty());
  };
  auto rejects = [&log](bool (*validate)(const mojo::internal::InterfaceInfo&,
                                         mojo::Message*),
                        const mojo::internal::InterfaceInfo& info,
                        mojo::Message message,
                        mojo::internal::ValidationError error) {
    CHECK(!validate(info, &message));
    CHECK(log.Take() == Errors({error}));
  };

  // Ordinals index the first table directly and are searched in the second.
  accepts(ValidateRequest, Probe::Info_, Raw(kEcho, kCall, {16, 0, 5, 0}));
  accepts(ValidateResponse, Probe::Info_, Raw(kEcho, kReply, {16, 0, 5, 0}));
  accepts(ValidateRequest, Sparse::Info_,
          Raw(kSparseNotify, kRequest, {16, 0, 5, 0}));

  for (uint32_t name : {3u, 7u, 899u, 0xFFFFFFF0u}) {
    rejects(ValidateRequest, Probe::Info_, Raw(name, kCall, {16, 0, 5, 0}),
            mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD);
    rejects(ValidateResponse, Probe::Info_, Raw(name, kReply, {16, 0, 5, 0}),
            mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD);
  }
  for (uint32_t name : {0u, 1u, 6u, 8u, 901u}) {
    rejects(ValidateRequest, Sparse::Info_,
            Raw(name, kRequest, {16, 0, 5, 0}),
            mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD);
  }
  // These methods exist, but have no response.
  rejects(ValidateResponse, Probe::Info_, Raw(kSend, kReply, {16, 0, 5, 0}),
          mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD);
  rejects(ValidateResponse, Sparse::Info_,
          Raw(kSparseNotify, kReply, {16, 0, 5, 0}),
          mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD);

  // The header has to agree with the method. Flags come before the payload.
  rejects(ValidateRequest, Probe::Info_, Raw(kEcho, kRequest, {}),
          mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_INVALID_FLAGS);
  rejects(ValidateRequest, Probe::Info_, Raw(kEcho, kReply, {16, 0, 5, 0}),
          mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_INVALID_FLAGS);
  rejects(ValidateRequest, Sparse::Info_,
          Raw(kSparseNotify, kCall, {16, 0, 5, 0}),
          mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_INVALID_FLAGS);
  rejects(ValidateResponse, Probe::Info_, Raw(kEcho, kCall, {16, 0, 5, 0}),
          mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_INVALID_FLAGS);

  // The payload is checked in both directions.
  rejects(ValidateRequest, Probe::Info_, Raw(kEcho, kCall, {}),
          mojo::internal::VALIDATION_ERROR_ILLEGAL_MEMORY_RANGE);
  rejects(ValidateResponse, Probe::Info_, Raw(kEcho, kReply, {16, 0}),
          mojo::internal::VALIDATION_ERROR_ILLEGAL_MEMORY_RANGE);
  rejects(ValidateRequest, Probe::Info_, Raw(kEcho, kCall, {8, 0, 5, 0}),
          mojo::internal::VALIDATION_ERROR_UNEXPECTED_STRUCT_HEADER);

  // The endpoint matches these against pending requests instead.
  accepts(ValidateResponse, OneWay::Info_, Raw(0, kReply, {}));
}

void Write(mojo::MessagePipeHandle pipe, mojo::Message message) {
  CHECK(mojo::WriteMessageNew(pipe, message.TakeMojoMessage(),
                              MOJO_WRITE_MESSAGE_FLAG_NONE) == MOJO_RESULT_OK);
}

class Filter final : public mojo::MessageFilter {
 public:
  Filter(std::vector<std::string>* log, bool accept)
      : log_(log), accept_(accept) {}

  bool WillDispatch(mojo::Message* message) override {
    log_->push_back("will");
    return accept_;
  }
  void DidDispatchOrReject(mojo::Message* message, bool accepted) override {
    log_->push_back(accepted ? "accepted" : "rejected");
  }

 private:
  std::vector<std::string>* const log_;
  const bool accept_;
};

void CheckBadMessages() {
  ErrorLog log;
  constexpr uint32_t kDelay = std::to_underlying(ProbeId::kDelay);
  constexpr uint32_t kEcho = std::to_underlying(ProbeId::kEcho);

  // A bad request closes the pipe without reaching the filter or the
  // implementation.
  {
    Sink target;
    std::vector<std::string> filtered;
    mojo::MessagePipe pipe;
    mojo::Receiver<Probe> receiver(
        &target, mojo::PendingReceiver<Probe>(std::move(pipe.handle1)));
    receiver.SetFilter(std::make_unique<Filter>(&filtered, true));
    base::RunLoop closed;
    receiver.set_disconnect_handler(closed.QuitClosure());
    Write(pipe.handle0.get(), Raw(kDelay, kCall, {16, 0, 5, 0}));
    base::RunLoop().RunUntilIdle();
    CHECK_EQ(target.replies.size(), 1u);
    CHECK(filtered == std::vector<std::string>({"will", "accepted"}));
    Write(pipe.handle0.get(), Raw(kDelay, kCall, {8, 0, 5, 0}));
    closed.Run();
    CHECK(log.Take() ==
          Errors({mojo::internal::VALIDATION_ERROR_UNEXPECTED_STRUCT_HEADER}));
    CHECK_EQ(target.replies.size(), 1u);
    CHECK_EQ(filtered.size(), 2u);
  }

  // A filter can refuse a valid message.
  {
    Sink target;
    std::vector<std::string> filtered;
    mojo::Remote<Probe> remote;
    mojo::Receiver<Probe> receiver(&target,
                                   remote.BindNewPipeAndPassReceiver());
    receiver.SetFilter(std::make_unique<Filter>(&filtered, false));
    base::RunLoop closed;
    remote.set_disconnect_handler(closed.QuitClosure());
    remote->Delay(1, base::BindOnce([](uint32_t) { CHECK(false); }));
    closed.Run();
    CHECK(filtered == std::vector<std::string>({"will"}));
    CHECK(target.replies.empty());
    CHECK(log.Take().empty());
  }

  // The implementation can close its receiver, along with the filter, while
  // it handles a message.
  {
    Sink target;
    std::vector<std::string> filtered;
    mojo::Remote<Probe> remote;
    mojo::Receiver<Probe> receiver(&target,
                                   remote.BindNewPipeAndPassReceiver());
    receiver.SetFilter(std::make_unique<Filter>(&filtered, true));
    target.on_echo = base::BindRepeating(
        [](mojo::Receiver<Probe>* self, uint32_t) { self->reset(); },
        base::Unretained(&receiver));
    base::RunLoop closed;
    remote.set_disconnect_handler(closed.QuitClosure());
    remote->Echo(1, base::BindOnce([](uint32_t) { CHECK(false); }));
    closed.Run();
    CHECK(filtered == std::vector<std::string>({"will"}));
  }

  // Responses have to be valid, and to match the request they name.
  auto respond = [&log](mojo::Message response, bool expect_reply,
                        const Errors& errors) {
    mojo::MessagePipe pipe;
    mojo::Remote<Probe> remote(
        mojo::PendingRemote<Probe>(std::move(pipe.handle0), 0));
    bool replied = false;
    bool closed = false;
    remote.set_disconnect_handler(base::BindOnce(
        [](bool* out) { *out = true; }, base::Unretained(&closed)));
    remote->Delay(1, base::BindOnce(
                         [](bool* out, uint32_t value) {
                           CHECK_EQ(value, 5u);
                           *out = true;
                         },
                         base::Unretained(&replied)));
    response.set_request_id(1);
    Write(pipe.handle1.get(), std::move(response));
    base::RunLoop().RunUntilIdle();
    CHECK_EQ(replied, expect_reply);
    CHECK_EQ(closed, !expect_reply);
    CHECK(log.Take() == errors);
  };
  respond(Raw(kDelay, kReply, {16, 0, 5, 0}), true, {});
  respond(Raw(kEcho, kReply, {16, 0, 5, 0}), false, {});
  respond(Raw(kDelay, kReply, {8, 0, 5, 0}), false,
          {mojo::internal::VALIDATION_ERROR_UNEXPECTED_STRUCT_HEADER});
  respond(Raw(77, kReply, {16, 0, 5, 0}), false,
          {mojo::internal::VALIDATION_ERROR_MESSAGE_HEADER_UNKNOWN_METHOD});

  // Nothing can be pending on an interface without responses.
  {
    mojo::MessagePipe pipe;
    mojo::Remote<OneWay> remote(
        mojo::PendingRemote<OneWay>(std::move(pipe.handle0), 0));
    base::RunLoop closed;
    remote.set_disconnect_handler(closed.QuitClosure());
    mojo::Message response = Raw(0, kReply, {16, 0, 5, 0});
    response.set_request_id(1);
    Write(pipe.handle1.get(), std::move(response));
    closed.Run();
    CHECK(log.Take().empty());
  }

#if !DCHECK_IS_ON()
  // Dropping a reply closes the pipe. This is a DCHECK failure otherwise.
  {
    Sink target;
    mojo::Remote<Probe> remote;
    mojo::Receiver<Probe> receiver(&target,
                                   remote.BindNewPipeAndPassReceiver());
    base::RunLoop closed;
    remote.set_disconnect_handler(closed.QuitClosure());
    remote->Delay(1, base::BindOnce([](uint32_t) { CHECK(false); }));
    base::RunLoop().RunUntilIdle();
    CHECK_EQ(target.replies.size(), 1u);
    target.replies.clear();
    closed.Run();
  }
#endif
}

class SparseSink final : public Sparse {
 public:
  void Notify(uint32_t value) override { notified += value; }

  void Rename(const std::string& name, RenameCallback reply) override {
    if (name.empty()) {
      std::move(reply).Run(
          base::unexpected(vimbrowser::mojom::Problem::New(22)));
      return;
    }
    std::move(reply).Run(base::ok("new " + name));
  }

  void Join(const std::vector<std::string>& parts,
            JoinCallback reply) override {
    std::string text;
    for (const auto& part : parts) {
      text += part;
    }
    std::move(reply).Run(text, static_cast<uint32_t>(parts.size()) + notified);
  }

  uint32_t notified = 0;
};

void CheckReplyTypes() {
  mojo::ScopedAllowSyncCallForTesting allow_sync;
  base::Thread service("sparse");
  CHECK(service.Start());
  mojo::Remote<Sparse> remote;
  service.task_runner()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](mojo::PendingReceiver<Sparse> receiver) {
                       mojo::MakeSelfOwnedReceiver(
                           std::make_unique<SparseSink>(), std::move(receiver));
                     },
                     remote.BindNewPipeAndPassReceiver()));
  remote->Notify(3);

  std::string text;
  uint32_t count = 0;
  CHECK(remote->Join({"a", "", "bc"}, &text, &count));
  CHECK_EQ(text, "abc");
  // Notify() arrived first.
  CHECK_EQ(count, 6u);

  base::RunLoop loop;
  remote->Rename("name", base::BindOnce([](Sparse::RenameResult result) {
                   CHECK(result.has_value());
                   CHECK_EQ(result.value(), "new name");
                 }));
  remote->Rename("", base::BindOnce(
                         [](base::OnceClosure quit,
                            Sparse::RenameResult result) {
                           CHECK(!result.has_value());
                           CHECK_EQ(result.error()->code, 22u);
                           std::move(quit).Run();
                         },
                         loop.QuitClosure()));
  loop.Run();
  remote.reset();
  service.Stop();
}

using Shapes = vimbrowser::mojom::Shapes;
using vimbrowser::mojom::Kind;
using vimbrowser::mojom::Node;
using vimbrowser::mojom::NodePtr;
using vimbrowser::mojom::Value;
using vimbrowser::mojom::ValuePtr;

// Keeps the last message sent by a proxy, instead of writing it to a pipe.
class Capture final : public mojo::MessageReceiverWithResponder {
 public:
  bool Accept(mojo::Message* message) override {
    last = std::move(*message);
    return true;
  }
  bool AcceptWithResponder(
      mojo::Message* message,
      std::unique_ptr<mojo::MessageReceiver> responder) override {
    CHECK(responder);
    return Accept(message);
  }

  // The payload of the last message, which can be changed in place.
  base::span<uint32_t> words() {
    return UNSAFE_BUFFERS(
        base::span(reinterpret_cast<uint32_t*>(last.mutable_payload()),
                   last.payload_num_bytes() / sizeof(uint32_t)));
  }

  mojo::Message last;
};

NodePtr MakeNodes(uint32_t count) {
  NodePtr node;
  for (uint32_t i = 0; i < count; ++i) {
    node = Node::New(i, std::move(node));
  }
  return node;
}

// Generated validators and serializers share code for each shape of field. This
// covers all shapes, and the exact bytes.
void CheckShapes() {
  using mojo::internal::ValidateRequest;
  ErrorLog log;
  Capture sent;
  vimbrowser::mojom::ShapesProxy proxy(&sent);
  auto accepts = [&] {
    CHECK(ValidateRequest(Shapes::Info_, &sent.last));
    CHECK(log.Take().empty());
  };
  // Changes one word, and then restores it.
  auto check = [&](size_t index, uint32_t value, Errors errors) {
    const uint32_t old = std::exchange(sent.words()[index], value);
    CHECK_NE(old, value);
    CHECK_EQ(ValidateRequest(Shapes::Info_, &sent.last), errors.empty());
    CHECK(log.Take() == errors);
    sent.words()[index] = old;
  };

  proxy.Visit(7, "ab", Node::New(1, Node::New(2, nullptr)), Value::NewNumber(9),
              true, Kind::kSecond);
  constexpr uint32_t kVisit[] = {
      56, 0, 7, 1, 40, 0, 48, 0,  // header, id, last, name, node
      16, 0, 9, 0, 2, 0,          // value, kind
      10, 2, 0x6261, 0,           // "ab"
      24, 0, 1, 0, 8, 0,          // first node
      24, 0, 2, 0, 0, 0,          // second node
  };
  CHECK(std::ranges::equal(sent.words(), kVisit));
  accepts();
  check(4, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(4, 44, {mojo::internal::VALIDATION_ERROR_MISALIGNED_OBJECT});
  check(4, 4096, {mojo::internal::VALIDATION_ERROR_ILLEGAL_MEMORY_RANGE});
  check(5, 1, {mojo::internal::VALIDATION_ERROR_ILLEGAL_POINTER});
  check(6, 0, {});
  // The node would overlap the string.
  check(6, 32, {mojo::internal::VALIDATION_ERROR_ILLEGAL_MEMORY_RANGE});
  check(7, 1, {mojo::internal::VALIDATION_ERROR_ILLEGAL_POINTER});
  check(8, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(9, 7, {mojo::internal::VALIDATION_ERROR_UNKNOWN_UNION_TAG});
  check(12, 5, {mojo::internal::VALIDATION_ERROR_UNKNOWN_ENUM_VALUE});
  check(14, 9, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_ARRAY_HEADER});
  check(18, 16, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_STRUCT_HEADER});
  check(22, 0, {});
  check(23, 1, {mojo::internal::VALIDATION_ERROR_ILLEGAL_POINTER});

  // The null pointer in the last node counts as well.
  proxy.Visit(0, "", MakeNodes(199), Value::NewNode(MakeNodes(1)), false,
              Kind::kFirst);
  accepts();
  proxy.Visit(0, "", MakeNodes(200), Value::NewNumber(0), false, Kind::kFirst);
  CHECK(!ValidateRequest(Shapes::Info_, &sent.last));
  CHECK(log.Take() ==
        Errors({mojo::internal::VALIDATION_ERROR_MAX_RECURSION_DEPTH}));

  // A union refers to its struct from outside the params.
  proxy.Visit(0, "", nullptr, Value::NewNode(MakeNodes(1)), false,
              Kind::kFirst);
  accepts();
  check(10, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(11, 1, {mojo::internal::VALIDATION_ERROR_ILLEGAL_POINTER});

  std::vector<NodePtr> nodes;
  nodes.push_back(MakeNodes(1));
  std::vector<ValuePtr> values;
  values.push_back(Value::NewNumber(3));
  values.push_back(nullptr);
  mojo::PendingRemote<OneWay> peer;
  auto receiver = peer.InitWithNewPipeAndPassReceiver();
  base::flat_map<std::string, uint32_t> counts;
  counts["k"] = 5;
  proxy.Collect({"a", "b"}, counts, std::move(nodes), std::move(values),
                {Kind::kFirst, Kind::kSecond}, std::move(peer),
                mojo::NullRemote());
  CHECK_EQ(sent.words().size(), 72u);
  accepts();
  constexpr uint32_t kInvalid = 0xFFFFFFFF;
  check(2, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(12, kInvalid,
        {mojo::internal::VALIDATION_ERROR_UNEXPECTED_INVALID_HANDLE});
  check(12, 5, {mojo::internal::VALIDATION_ERROR_ILLEGAL_HANDLE});
  // The same handle twice.
  check(14, 0, {mojo::internal::VALIDATION_ERROR_ILLEGAL_HANDLE});
  // names
  check(16, 16, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_ARRAY_HEADER});
  check(18, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(19, 1, {mojo::internal::VALIDATION_ERROR_ILLEGAL_POINTER});
  // counts
  check(31, 1, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_STRUCT_HEADER});
  check(32, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(34, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(45, 0,
        {mojo::internal::VALIDATION_ERROR_DIFFERENT_SIZED_ARRAYS_IN_MAP});
  // nodes
  check(50, 0, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_NULL_POINTER});
  check(51, 1, {mojo::internal::VALIDATION_ERROR_ILLEGAL_POINTER});
  // values, which may be null
  check(60, 0, {});
  check(61, 7, {mojo::internal::VALIDATION_ERROR_UNKNOWN_UNION_TAG});
  // kinds
  check(69, 1, {mojo::internal::VALIDATION_ERROR_UNEXPECTED_ARRAY_HEADER});
  check(70, 9, {mojo::internal::VALIDATION_ERROR_UNKNOWN_ENUM_VALUE});

  // Messages without parameters are only a header.
  constexpr uint32_t kEmpty[] = {8, 0};
  proxy.Ping();
  CHECK_EQ(sent.last.name(),
           std::to_underlying(vimbrowser::mojom::messages::Shapes::kPing));
  CHECK(!sent.last.has_flag(kCall));
  CHECK(std::ranges::equal(sent.words(), kEmpty));
  accepts();
  proxy.Finish(base::DoNothing());
  CHECK_EQ(sent.last.name(),
           std::to_underlying(vimbrowser::mojom::messages::Shapes::kFinish));
  CHECK(sent.last.has_flag(kCall));
  CHECK(std::ranges::equal(sent.words(), kEmpty));
  accepts();
}

// Reports about an array say which element is wrong, or which size it needs.
void CheckArrayReports() {
  std::string report;
  mojo::internal::SetIsValidationErrorLoggingSuppressedForTesting(true);
  mojo::SetDefaultProcessErrorHandler(base::BindRepeating(
      [](std::string* out, const std::string& error) { *out = error; },
      base::Unretained(&report)));
  Capture sent;
  vimbrowser::mojom::ShapesProxy proxy(&sent);
  // Changes one word, and then restores it.
  auto check = [&](size_t index, uint32_t value, const std::string& expected) {
    const uint32_t old = std::exchange(sent.words()[index], value);
    report.clear();
    CHECK(!mojo::internal::ValidateRequest(Shapes::Info_, &sent.last));
    CHECK_EQ(report, "Validation failed for vimbrowser.mojom.Shapes [" +
                         expected + "]");
    sent.words()[index] = old;
    CHECK(mojo::internal::ValidateRequest(Shapes::Info_, &sent.last));
  };

  mojo::PendingRemote<OneWay> peer;
  auto receiver = peer.InitWithNewPipeAndPassReceiver();
  proxy.Collect({"a", "b"}, {}, {}, {}, {Kind::kFirst, Kind::kSecond},
                std::move(peer), mojo::NullRemote());
  // The second name.
  check(20, 0,
        "VALIDATION_ERROR_UNEXPECTED_NULL_POINTER (null in array expecting "
        "valid pointers: array size - 2; index - 1)");
  // The kinds come last.
  check(sent.words().size() - 3, 1,
        "VALIDATION_ERROR_UNEXPECTED_ARRAY_HEADER (fixed-size array has wrong "
        "number of elements: array size - 1; expected size - 2)");

  std::vector<ValuePtr> values;
  values.push_back(Value::NewNumber(3));
  mojo::MessagePipe pipe;
  std::vector<mojo::ScopedMessagePipeHandle> pipes;
  pipes.push_back(std::move(pipe.handle0));
  proxy.Require(std::move(values), std::move(pipes));
  CHECK_EQ(sent.words().size(), 16u);
  check(8, 0,
        "VALIDATION_ERROR_UNEXPECTED_NULL_POINTER (null in array expecting "
        "valid unions: array size - 1; index - 0)");
  check(14, 0xFFFFFFFF,
        "VALIDATION_ERROR_UNEXPECTED_INVALID_HANDLE (invalid handle or "
        "interface ID in array expecting valid handles or interface IDs: "
        "array size - 1; index - 0)");

  mojo::SetDefaultProcessErrorHandler({});
  mojo::internal::SetIsValidationErrorLoggingSuppressedForTesting(false);
}

class ShapesSink final : public Shapes {
 public:
  void Visit(uint32_t id,
             const std::string& name,
             NodePtr node,
             ValuePtr value,
             bool last,
             Kind kind) override {
    CHECK_EQ(id, 7u);
    CHECK_EQ(name, std::string(100000, 'x'));
    CHECK_EQ(node->id, 1u);
    CHECK_EQ(node->next->id, 0u);
    CHECK(!node->next->next);
    CHECK_EQ(value->get_node()->id, 0u);
    CHECK(last);
    CHECK(kind == Kind::kSecond);
    ++calls;
  }

  void Collect(const std::vector<std::string>& names,
               const base::flat_map<std::string, uint32_t>& counts,
               std::vector<NodePtr> nodes,
               std::vector<ValuePtr> values,
               const std::vector<Kind>& kinds,
               mojo::PendingRemote<OneWay> peer,
               mojo::PendingRemote<OneWay> other) override {
    CHECK(names == std::vector<std::string>({"a", "", "ccc"}));
    CHECK_EQ(counts.size(), 2u);
    CHECK_EQ(counts.at("k"), 5u);
    CHECK_EQ(counts.at("long key"), 6u);
    CHECK_EQ(nodes.size(), 2u);
    CHECK_EQ(nodes[1]->id, 2u);
    CHECK_EQ(values.size(), 2u);
    CHECK(!values[0]);
    CHECK_EQ(values[1]->get_number(), 3u);
    CHECK(kinds == std::vector<Kind>({Kind::kSecond, Kind::kFirst}));
    CHECK(peer.is_valid());
    CHECK(!other.is_valid());
    ++calls;
  }

  void Ping() override { ++calls; }
  void Finish(FinishCallback reply) override { std::move(reply).Run(); }
  void Require(std::vector<ValuePtr> values,
               std::vector<mojo::ScopedMessagePipeHandle> pipes) override {
    CHECK(false);
  }

  int calls = 0;
};

// The fields written after an object must survive the message moving in memory
// while it grows, and the other end has to read back what was sent.
void CheckShapesRoundTrip() {
  ShapesSink target;
  mojo::Remote<Shapes> remote;
  mojo::Receiver<Shapes> receiver(&target, remote.BindNewPipeAndPassReceiver());
  remote->Visit(7, std::string(100000, 'x'), MakeNodes(2),
                Value::NewNode(MakeNodes(1)), true, Kind::kSecond);
  std::vector<NodePtr> nodes;
  nodes.push_back(MakeNodes(1));
  nodes.push_back(MakeNodes(3));
  std::vector<ValuePtr> values;
  values.push_back(nullptr);
  values.push_back(Value::NewNumber(3));
  mojo::PendingRemote<OneWay> peer;
  auto peer_receiver = peer.InitWithNewPipeAndPassReceiver();
  base::flat_map<std::string, uint32_t> counts;
  counts["k"] = 5;
  counts["long key"] = 6;
  remote->Collect({"a", "", "ccc"}, counts, std::move(nodes), std::move(values),
                  {Kind::kSecond, Kind::kFirst}, std::move(peer),
                  mojo::NullRemote());
  remote->Ping();
  base::RunLoop loop;
  remote->Finish(loop.QuitClosure());
  loop.Run();
  CHECK_EQ(target.calls, 3);
}

}  // namespace

int main(int argc, char** argv) {
  base::AtExitManager cleanup;
  base::CommandLine::Init(argc, argv);
  base::FeatureList::InitInstance("", "");
  base::SingleThreadTaskExecutor executor;
  mojo::core::Init();
  for (int i = 0; i < 20; ++i) {
    CheckCancellations(true);
    CheckCancellations(false);
    CheckDescriptions();
    CheckFlushAndIdle();
    CheckReplies();
    CheckValidators();
    CheckBadMessages();
    CheckShapes();
    CheckArrayReports();
    CheckShapesRoundTrip();
  }
  base::RunLoop().RunUntilIdle();
  CheckSharedRemote();
  CheckReplyTypes();
  mojo::core::ShutDown();
  std::puts(
      "PASS trap ordering, concurrent cancellation, async flush, idle, "
      "disconnect, validation, filters, reply types, wire format");
}

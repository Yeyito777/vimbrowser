// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Run via scripts/test-engine-mojo.sh. This uses the shipping Mojo
// implementation and a real local message loop, without Chromium's standalone
// test runner.

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "base/at_exit.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/run_loop.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/single_thread_task_executor.h"
#include "base/threading/thread.h"
#include "base/time/time.h"
#include "mojo/core/embedder/embedder.h"
#include "mojo/public/c/system/functions.h"
#include "mojo/public/c/system/trap.h"
#include "mojo/public/cpp/bindings/async_flusher.h"
#include "mojo/public/cpp/bindings/lib/validation_context.h"
#include "mojo/public/cpp/bindings/pending_flush.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "mojo/public/cpp/bindings/shared_remote.h"
#include "mojo/public/cpp/bindings/sync_call_restrictions.h"
#include "mojo/public/cpp/system/message_pipe.h"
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
  }
  base::RunLoop().RunUntilIdle();
  CheckSharedRemote();
  mojo::core::ShutDown();
  std::puts(
      "PASS trap ordering, concurrent cancellation, async flush, idle, "
      "disconnect");
}

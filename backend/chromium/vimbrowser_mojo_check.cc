// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Run via scripts/test-engine-mojo.sh. This uses the shipping Mojo
// implementation and a real local message loop, without Chromium's standalone
// test runner.

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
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
#include "base/time/time.h"
#include "mojo/core/embedder/embedder.h"
#include "mojo/public/c/system/functions.h"
#include "mojo/public/c/system/trap.h"
#include "mojo/public/cpp/bindings/async_flusher.h"
#include "mojo/public/cpp/bindings/lib/validation_context.h"
#include "mojo/public/cpp/bindings/pending_flush.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/message_pipe.h"
#include "mojo/public/mojom/base/binder.mojom.h"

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

class Sink final : public mojo_base::mojom::Binder {
 public:
  void Bind(mojo::GenericPendingReceiver receiver) override {
    CHECK(receiver.is_valid());
    seen.push_back(receiver.interface_name().value());
  }

  std::vector<std::string> seen;
};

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
  mojo::Remote<mojo_base::mojom::Binder> a;
  mojo::Remote<mojo_base::mojom::Binder> b;
  mojo::Receiver<mojo_base::mojom::Binder> first(
      &target, a.BindNewPipeAndPassReceiver());
  mojo::Receiver<mojo_base::mojom::Binder> second(
      &target, b.BindNewPipeAndPassReceiver());
  auto send = [](auto& remote, const char* name) {
    mojo::MessagePipe pipe;
    remote->Bind(mojo::GenericPendingReceiver(name, std::move(pipe.handle0)));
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
  }
  base::RunLoop().RunUntilIdle();
  mojo::core::ShutDown();
  std::puts(
      "PASS trap ordering, concurrent cancellation, async flush, idle, "
      "disconnect");
}

// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Times the shipping Mojo bindings on one thread, without a browser. Build and
// compare two versions with scripts/measure-engine-mojo.py.
//
//   control    code which no binding goes through
//   validate   everything checked in a received request, or in a reply
//   serialize  from a call, or a struct, to a message which is then dropped
//   dispatch   from a validated message to the call of an implementation
//   reply      dispatch of a request, plus sending its reply
//   roundtrip  calls through a pipe and the event loop, with their replies
//
// Switches: --filter=TEXT --repeats=N --sample-ms=N --json --list

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/at_exit.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/command_line.h"
#include "base/compiler_specific.h"
#include "base/containers/flat_map.h"
#include "base/containers/span.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/run_loop.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/single_thread_task_executor.h"
#include "base/time/time.h"
#include "mojo/core/embedder/embedder.h"
#include "mojo/public/cpp/bindings/lib/generated_code_util.h"
#include "mojo/public/cpp/bindings/message.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/message_pipe.h"
#include "vimbrowser_tests/bench.test-mojom.h"

namespace {

namespace mojom = vimbrowser::bench::mojom;

// Keeps the result of the arithmetic control alive.
volatile uint64_t g_sink = 0;

uint64_t Hash(base::span<const uint8_t> bytes,
              uint64_t hash = 14695981039346656037u) {
  for (uint8_t byte : bytes) {
    hash = (hash ^ byte) * 1099511628211u;
  }
  return hash;
}

base::span<const uint8_t> Payload(const mojo::Message& message) {
  // SAFETY: The message owns this many bytes of payload.
  return UNSAFE_BUFFERS(
      base::span(message.payload(), size_t{message.payload_num_bytes()}));
}

// CPU time of this thread. Other processes on the machine disturb it less.
base::TimeDelta Now() {
  static const bool use_thread_time = base::ThreadTicks::IsSupported();
  return use_thread_time ? base::ThreadTicks::Now() - base::ThreadTicks()
                         : base::TimeTicks::Now() - base::TimeTicks();
}

struct Case {
  std::string name;
  // Describe the data, to show that two builds did the same work.
  size_t bytes;
  uint64_t hash;
  // Operations in one call of `run(1)`.
  uint32_t scale;
  std::function<void(uint64_t count)> run;
};

struct Result {
  uint64_t count = 1;
  std::vector<double> samples;  // Nanoseconds per operation.
};

// Holds or drops what a proxy sends, instead of writing it to a pipe.
class Capture final : public mojo::MessageReceiverWithResponder {
 public:
  explicit Capture(bool keep) : keep_(keep) {}

  bool Accept(mojo::Message* message) override {
    ++count;
    if (keep_) {
      last = std::move(*message);
    }
    return true;
  }
  bool AcceptWithResponder(
      mojo::Message* message,
      std::unique_ptr<mojo::MessageReceiver> responder) override {
    return Accept(message);
  }

  uint64_t count = 0;
  mojo::Message last;

 private:
  const bool keep_;
};

// Receives the reply of an implementation.
class ReplyCapture final : public mojo::MessageReceiverWithStatus {
 public:
  // `last` is null to drop the reply.
  ReplyCapture(uint64_t* count, mojo::Message* last)
      : count_(count), last_(last) {}

  bool Accept(mojo::Message* message) override {
    ++*count_;
    if (last_) {
      *last_ = std::move(*message);
    }
    return true;
  }
  bool IsConnected() override { return true; }
  void IsConnectedAsync(base::OnceCallback<void(bool)> callback) override {
    std::move(callback).Run(true);
  }

 private:
  const raw_ptr<uint64_t> count_;
  const raw_ptr<mojo::Message> last_;
};

mojom::ItemPtr MakeItem(uint32_t id) {
  return mojom::Item::New(id, "item " + base::NumberToString(id),
                          mojom::Rect::New(1, 2, 640, 480),
                          std::vector<std::string>{"first", "second tag"});
}

mojom::TreePtr MakeTree(int depth, uint32_t* id) {
  std::vector<mojom::TreePtr> children;
  for (int i = 0; depth && i < 3; ++i) {
    children.push_back(MakeTree(depth - 1, id));
  }
  return mojom::Tree::New(MakeItem((*id)++), std::move(children));
}

std::vector<std::string> MakeStrings(size_t count) {
  std::vector<std::string> strings;
  for (size_t i = 0; i < count; ++i) {
    strings.push_back("text number " + base::NumberToString(i));
  }
  return strings;
}

mojom::SettingsPtr MakeSettings() {
  auto settings = mojom::Settings::New();
  settings->a = true;
  settings->b = -2;
  settings->c = 3.5;
  settings->d = mojom::Mode::kOn;
  settings->f = 6;
  settings->g = 7.5f;
  settings->h = 8;
  settings->i = true;
  settings->j = 10;
  settings->k = 11;
  settings->l = mojom::Mode::kAuto;
  settings->m = -13;
  settings->n = 14;
  settings->p = 16.5;
  return settings;
}

mojom::EverythingPtr MakeEverything() {
  auto all = mojom::Everything::New();
  all->id = 1;
  all->name = "everything";
  all->visible = true;
  all->item = MakeItem(2);
  all->value = mojom::Value::NewItem(MakeItem(3));
  all->mode = mojom::Mode::kOn;
  for (uint32_t i = 0; i < 4; ++i) {
    all->counts["count " + base::NumberToString(i)] = i;
    all->items.push_back(MakeItem(10 + i));
  }
  all->time = 123456789;
  all->values.push_back(mojom::Value::NewNumber(5));
  all->values.push_back(nullptr);
  all->values.push_back(mojom::Value::NewText("value"));
  all->modes = {mojom::Mode::kOff, mojom::Mode::kOn, mojom::Mode::kAuto};
  all->data = std::vector<uint8_t>(64, 7);
  return all;
}

class BenchImpl final : public mojom::Bench {
 public:
  void Nothing() override { ++calls; }
  void Small(uint32_t, bool, int64_t) override { ++calls; }
  void Text(const std::string&) override { ++calls; }
  void Strings(const std::vector<std::string>&) override { ++calls; }
  void Bytes(const std::vector<uint8_t>&) override { ++calls; }
  void Nested(mojom::TreePtr) override { ++calls; }
  void Options(mojom::SettingsPtr) override { ++calls; }
  void Mixed(mojom::EverythingPtr) override { ++calls; }
  void Endpoints(mojo::PendingRemote<mojom::Peer>,
                 mojo::PendingRemote<mojom::Peer>,
                 mojo::ScopedMessagePipeHandle) override {
    ++calls;
  }
  void Finish(FinishCallback reply) override {
    ++calls;
    std::move(reply).Run();
  }
  void Add(uint32_t a, uint32_t b, AddCallback reply) override {
    ++calls;
    std::move(reply).Run(a + b);
  }
  void Lookup(const std::string& key, LookupCallback reply) override {
    ++calls;
    std::move(reply).Run(MakeItem(static_cast<uint32_t>(key.size())), names_);
  }

  uint64_t calls = 0;

 private:
  const std::vector<std::string> names_ = MakeStrings(4);
};

class Suite {
 public:
  Suite() : keep_proxy_(&keep_), drop_proxy_(&drop_) {
    AddControls();
    AddRequests();
    AddReplies();
    AddRoundTrips();
  }
  Suite(const Suite&) = delete;
  Suite& operator=(const Suite&) = delete;

  std::vector<Case>& cases() { return cases_; }

 private:
  template <typename Operation>
  void Add(std::string name,
           size_t bytes,
           uint64_t hash,
           Operation operation,
           uint32_t scale = 1) {
    cases_.push_back(
        {std::move(name), bytes, hash, scale, [operation](uint64_t count) {
           for (uint64_t i = 0; i < count; ++i) {
             operation();
           }
         }});
  }

  template <typename Operation>
  void Add(std::string name,
           const mojo::Message& message,
           Operation operation) {
    Add(std::move(name), message.payload_num_bytes(), Hash(Payload(message)),
        operation);
  }

  // Outlives the cases which use it.
  mojo::Message* Keep(mojo::Message message) {
    messages_.push_back(std::make_unique<mojo::Message>(std::move(message)));
    return messages_.back().get();
  }

  // The message which `send` makes a proxy send.
  template <typename Send>
  mojo::Message* Request(Send send) {
    const uint64_t before = keep_.count;
    send(keep_proxy_);
    CHECK_EQ(keep_.count, before + 1);
    return Keep(std::move(keep_.last));
  }

  void AddControls() {
    static const std::vector<uint8_t> data(4096, 7);
    Add("control/arithmetic", data.size(), Hash(data),
        [] { g_sink = Hash(data, g_sink); });

    pipe_ = std::make_unique<mojo::MessagePipe>();
    Add("control/raw pipe", 64, Hash(base::span(data).first(64u)), [this] {
      CHECK_EQ(mojo::WriteMessageRaw(pipe_->handle0.get(), data.data(), 64,
                                     nullptr, 0, MOJO_WRITE_MESSAGE_FLAG_NONE),
               MOJO_RESULT_OK);
      std::vector<uint8_t> bytes;
      std::vector<mojo::ScopedHandle> handles;
      CHECK_EQ(mojo::ReadMessageRaw(pipe_->handle1.get(), &bytes, &handles,
                                    MOJO_READ_MESSAGE_FLAG_NONE),
               MOJO_RESULT_OK);
      CHECK_EQ(bytes.size(), 64u);
    });
  }

  void AddValidate(const std::string& name, mojo::Message* message) {
    auto operation = [message] {
      CHECK(mojo::internal::ValidateRequest(mojom::Bench::Info_, message));
    };
    operation();
    Add("validate/" + name, *message, operation);
  }

  void AddDispatch(const std::string& name, mojo::Message* message) {
    auto operation = [this, message] {
      CHECK(mojom::BenchStubDispatch::Accept(&impl_, message));
    };
    const uint64_t before = impl_.calls;
    operation();
    CHECK_EQ(impl_.calls, before + 1);
    Add("dispatch/" + name, *message, operation);
  }

  // A request whose parameters aren't consumed by sending it.
  template <typename Send>
  void AddRequest(const std::string& name, Send send) {
    mojo::Message* message = Request(send);
    AddValidate(name, message);
    Add("serialize/" + name, *message, [this, send] { send(drop_proxy_); });
    AddDispatch(name, message);
  }

  // A request with one struct. Sending it would consume the struct, so the
  // struct is serialized on its own, like the proxy would.
  template <typename Pointer, typename Send>
  void AddStructRequest(const std::string& name,
                        const Pointer& value,
                        Send send) {
    mojo::Message* message =
        Request([&](mojom::Bench& bench) { send(bench, value.Clone()); });
    AddValidate(name, message);
    auto input = std::make_shared<Pointer>(value.Clone());
    auto operation = [input] {
      return Pointer::Struct::SerializeAsMessage(input.get());
    };
    Add("serialize/" + name, operation(),
        [operation] { CHECK(operation().is_serialized()); });
    AddDispatch(name, message);
  }

  void AddRequests() {
    static const std::string text = "a string of common length";
    static const std::vector<std::string> strings = MakeStrings(32);
    static const std::vector<uint8_t> bytes(4096, 7);
    AddRequest("nothing", [](mojom::Bench& bench) { bench.Nothing(); });
    AddRequest("small", [](mojom::Bench& bench) { bench.Small(1, true, 2); });
    AddRequest("text", [](mojom::Bench& bench) { bench.Text(text); });
    AddRequest("strings", [](mojom::Bench& bench) { bench.Strings(strings); });
    AddRequest("bytes", [](mojom::Bench& bench) { bench.Bytes(bytes); });

    uint32_t id = 0;
    AddStructRequest("nested", MakeTree(3, &id),
                     [](mojom::Bench& bench, mojom::TreePtr tree) {
                       bench.Nested(std::move(tree));
                     });
    AddStructRequest("options", MakeSettings(),
                     [](mojom::Bench& bench, mojom::SettingsPtr settings) {
                       bench.Options(std::move(settings));
                     });
    AddStructRequest("mixed", MakeEverything(),
                     [](mojom::Bench& bench, mojom::EverythingPtr all) {
                       bench.Mixed(std::move(all));
                     });

    // Creating the handles would dominate the time to send these, and
    // dispatching a message takes them from it.
    AddValidate("endpoints", Request([this](mojom::Bench& bench) {
                  mojo::PendingRemote<mojom::Peer> first;
                  mojo::PendingRemote<mojom::Peer> second;
                  peers_.push_back(first.InitWithNewPipeAndPassReceiver());
                  peers_.push_back(second.InitWithNewPipeAndPassReceiver());
                  mojo::MessagePipe pipe;
                  bench.Endpoints(std::move(first), std::move(second),
                                  std::move(pipe.handle0));
                }));
  }

  template <typename Send>
  void AddReply(const std::string& name, Send send) {
    mojo::Message* request = Request(send);
    AddValidate(name, request);
    Add("serialize/" + name, *request, [this, send] { send(drop_proxy_); });

    mojo::Message reply;
    uint64_t count = 0;
    CHECK(mojom::BenchStubDispatch::AcceptWithResponder(
        &impl_, request, std::make_unique<ReplyCapture>(&count, &reply)));
    CHECK_EQ(count, 1u);
    mojo::Message* kept = Keep(std::move(reply));
    auto validate = [kept] {
      CHECK(mojo::internal::ValidateResponse(mojom::Bench::Info_, kept));
    };
    validate();
    Add("validate/" + name + " reply", *kept, validate);
    Add("reply/" + name, *kept, [this, request] {
      uint64_t replies = 0;
      CHECK(mojom::BenchStubDispatch::AcceptWithResponder(
          &impl_, request, std::make_unique<ReplyCapture>(&replies, nullptr)));
      CHECK_EQ(replies, 1u);
    });
  }

  void AddReplies() {
    static const std::string key = "the key";
    AddReply("finish",
             [](mojom::Bench& bench) { bench.Finish(base::DoNothing()); });
    AddReply("add",
             [](mojom::Bench& bench) { bench.Add(1, 2, base::DoNothing()); });
    AddReply("lookup",
             [](mojom::Bench& bench) { bench.Lookup(key, base::DoNothing()); });
  }

  // `call` sends one request whose reply runs the given closure.
  template <typename Call>
  void AddRoundTrip(const std::string& name, Call call) {
    constexpr uint32_t kBatch = 32;
    Add(
        "roundtrip/" + name, 0, 0,
        [this, call] {
          base::RunLoop loop;
          uint32_t waiting = kBatch;
          auto replied = base::BindRepeating(
              [](uint32_t* remaining, const base::RepeatingClosure& quit) {
                if (!--*remaining) {
                  quit.Run();
                }
              },
              base::Unretained(&waiting), loop.QuitClosure());
          for (uint32_t i = 0; i < kBatch; ++i) {
            call(*remote_.get(), i, replied);
          }
          loop.Run();
          CHECK_EQ(waiting, 0u);
        },
        kBatch);
  }

  void AddRoundTrips() {
    receiver_.Bind(remote_.BindNewPipeAndPassReceiver());
    AddRoundTrip("finish", [](mojom::Bench& bench, uint32_t,
                              const base::RepeatingClosure& replied) {
      bench.Finish(replied);
    });
    AddRoundTrip("add", [](mojom::Bench& bench, uint32_t i,
                           const base::RepeatingClosure& replied) {
      bench.Add(i, 3,
                base::BindOnce(
                    [](const base::RepeatingClosure& done, uint32_t expected,
                       uint32_t sum) {
                      CHECK_EQ(sum, expected);
                      done.Run();
                    },
                    replied, i + 3));
    });
    AddRoundTrip("lookup", [](mojom::Bench& bench, uint32_t,
                              const base::RepeatingClosure& replied) {
      bench.Lookup("the key", base::BindOnce(
                                  [](const base::RepeatingClosure& done,
                                     mojom::ItemPtr item,
                                     const std::vector<std::string>& names) {
                                    CHECK_EQ(item->id, 7u);
                                    CHECK_EQ(names.size(), 4u);
                                    done.Run();
                                  },
                                  replied));
    });
  }

  std::vector<Case> cases_;
  std::vector<std::unique_ptr<mojo::Message>> messages_;
  std::vector<mojo::PendingReceiver<mojom::Peer>> peers_;
  std::unique_ptr<mojo::MessagePipe> pipe_;
  BenchImpl impl_;
  Capture keep_{true};
  Capture drop_{false};
  mojom::BenchProxy keep_proxy_;
  mojom::BenchProxy drop_proxy_;
  mojo::Receiver<mojom::Bench> receiver_{&impl_};
  mojo::Remote<mojom::Bench> remote_;
};

double Quantile(const std::vector<double>& sorted, double position) {
  const double index = position * (sorted.size() - 1);
  const size_t low = static_cast<size_t>(index);
  const size_t high = std::min(low + 1, sorted.size() - 1);
  return sorted[low] + (sorted[high] - sorted[low]) * (index - low);
}

uint32_t GetNumber(const char* name, uint32_t otherwise) {
  const auto& arguments = *base::CommandLine::ForCurrentProcess();
  if (!arguments.HasSwitch(name)) {
    return otherwise;
  }
  uint32_t value = 0;
  CHECK(base::StringToUint(arguments.GetSwitchValueASCII(name), &value) &&
        value > 0)
      << "--" << name << " needs a positive number";
  return value;
}

base::TimeDelta Time(const Case& test, uint64_t count) {
  const base::TimeDelta start = Now();
  test.run(count);
  return Now() - start;
}

void Run() {
  const auto& arguments = *base::CommandLine::ForCurrentProcess();
  const uint32_t repeats = GetNumber("repeats", 31);
  const base::TimeDelta sample = base::Milliseconds(GetNumber("sample-ms", 4));
  const std::string filter = arguments.GetSwitchValueASCII("filter");
  const bool json = arguments.HasSwitch("json");

  Suite suite;
  std::vector<Case>& cases = suite.cases();
  std::erase_if(cases, [&filter](const Case& test) {
    return test.name.find(filter) == std::string::npos;
  });
  CHECK(!cases.empty()) << "nothing matches --filter=" << filter;
  if (arguments.HasSwitch("list")) {
    for (const Case& test : cases) {
      std::printf("%s\n", test.name.c_str());
    }
    return;
  }

  // Find how often to repeat each operation. This warms up the caches too.
  std::vector<Result> results(cases.size());
  for (size_t i = 0; i < cases.size(); ++i) {
    while (Time(cases[i], results[i].count) < sample) {
      results[i].count *= 2;
    }
  }
  // Each round has one sample of every case and starts with a different one, so
  // that a slow moment doesn't hit all samples of the same case.
  for (uint32_t round = 0; round < repeats; ++round) {
    for (size_t i = 0; i < cases.size(); ++i) {
      const size_t index = (round + i) % cases.size();
      Result& result = results[index];
      result.samples.push_back(
          Time(cases[index], result.count).InMicrosecondsF() * 1000 /
          (static_cast<double>(result.count) * cases[index].scale));
    }
  }

  if (json) {
    std::printf("{\"repeats\": %u, \"cases\": [\n", repeats);
  } else {
    std::printf("%-26s %8s %16s %10s %10s %7s\n", "case", "bytes", "data",
                "median ns", "best ns", "iqr %");
  }
  for (size_t i = 0; i < cases.size(); ++i) {
    std::vector<double>& samples = results[i].samples;
    std::ranges::sort(samples);
    const double median = Quantile(samples, 0.5);
    const double range =
        100 * (Quantile(samples, 0.75) - Quantile(samples, 0.25)) / median;
    std::printf(
        json ? "{\"name\": \"%s\", \"bytes\": %zu, \"data\": \"%016llx\", "
               "\"median_ns\": %.3f, \"best_ns\": %.3f, \"iqr_percent\": "
               "%.2f}%s\n"
             : "%-26s %8zu %016llx %10.1f %10.1f %7.2f%s\n",
        cases[i].name.c_str(), cases[i].bytes,
        static_cast<unsigned long long>(cases[i].hash), median, samples.front(),
        range, json && i + 1 < cases.size() ? "," : "");
  }
  if (json) {
    std::printf("]}\n");
  }
}

}  // namespace

int main(int argc, char** argv) {
  base::AtExitManager cleanup;
  base::CommandLine::Init(argc, argv);
  base::FeatureList::InitInstance("", "");
  base::SingleThreadTaskExecutor executor;
  mojo::core::Init();
  Run();
  base::RunLoop().RunUntilIdle();
  mojo::core::ShutDown();
}

// Runs the real component update pipeline. See test-update-pipeline.py.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <expected>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <ranges>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#define CHECK(x) \
  ((x) ? void() : (std::cerr << "CHECK failed: " #x "\n", std::abort()))
#define SEQUENCE_CHECKER(name) static_assert(true)
#define DCHECK_CALLED_ON_VALID_SEQUENCE(name) static_assert(true)
#define VLOG(level) \
  if (true) {       \
  } else            \
    std::cerr
#define FROM_HERE 0

// The part of base the pipeline uses.

template <class T>
class scoped_refptr {
 public:
  scoped_refptr() = default;
  scoped_refptr(std::nullptr_t) {}
  scoped_refptr(T* p) : p_(p) {
    if (p_) p_->AddRef();
  }
  scoped_refptr(const scoped_refptr& o) : scoped_refptr(o.p_) {}
  scoped_refptr(scoped_refptr&& o) : p_(std::exchange(o.p_, nullptr)) {}
  scoped_refptr& operator=(scoped_refptr o) {
    std::swap(p_, o.p_);
    return *this;
  }
  ~scoped_refptr() {
    if (p_) p_->Release();
  }
  T* operator->() const { return p_; }
  T& operator*() const { return *p_; }
  explicit operator bool() const { return p_; }

 private:
  T* p_ = nullptr;
};

namespace base {

template <class T>
class RefCountedThreadSafe {
 public:
  void AddRef() const { ++refs_; }
  void Release() const {
    if (!--refs_) delete static_cast<const T*>(this);
  }

 private:
  mutable int refs_ = 0;
};
template <class T, class... A>
scoped_refptr<T> MakeRefCounted(A&&... a) {
  return scoped_refptr<T>(new T(std::forward<A>(a)...));
}

template <class T, class E>
using expected = std::expected<T, E>;
template <class E>
using unexpected = std::unexpected<E>;

struct FilePath {
  std::string path;
};
struct Version {};
template <class T>
class SequenceBound {};

struct DictValue {
  std::map<std::string, std::string> values;
  void Set(const std::string& k, const std::string& v) { values[k] = v; }
};

template <class S>
class RepeatingCallback;
template <class R, class... A>
class RepeatingCallback<R(A...)> {
 public:
  using Sig = R(A...);
  RepeatingCallback() = default;
  template <class F>
    requires(!std::is_same_v<std::decay_t<F>, RepeatingCallback> &&
             std::is_invocable_r_v<R, const std::decay_t<F>&, A...>)
  RepeatingCallback(F&& f) : f_(std::forward<F>(f)) {}
  R Run(A... a) const { return f_(std::forward<A>(a)...); }

 private:
  std::function<R(A...)> f_;
};
template <class S>
class OnceCallback;
template <class R, class... A>
class OnceCallback<R(A...)> {
 public:
  using Sig = R(A...);
  OnceCallback() = default;
  template <class F>
    requires(!std::is_same_v<std::decay_t<F>, OnceCallback> &&
             std::is_invocable_r_v<R, std::decay_t<F>, A...>)
  OnceCallback(F&& f) : f_(std::forward<F>(f)) {}
  OnceCallback(RepeatingCallback<R(A...)> callback)
      : f_([callback](A... a) { return callback.Run(std::forward<A>(a)...); }) {
  }
  R Run(A... a) && {
    CHECK(f_);
    return std::exchange(f_, nullptr)(std::forward<A>(a)...);
  }
  explicit operator bool() const { return bool(f_); }

 private:
  std::move_only_function<R(A...)> f_;
};
using OnceClosure = OnceCallback<void()>;

inline auto DoNothing() {
  return [](auto&&...) {};
}

// The signature of anything that can be bound, with the receiver of a member
// function as its first argument.
template <class F>
struct Traits : Traits<decltype(&F::operator())> {
  static constexpr bool kLambda = true;
};
template <class R, class... A>
struct Traits<R (*)(A...)> {
  static constexpr bool kLambda = false;
  using Sig = R(A...);
};
template <class C, class R, class... A>
struct Traits<R (C::*)(A...)> {
  static constexpr bool kLambda = false;
  using Sig = R(scoped_refptr<C>, A...);
  using Call = R(A...);
};
template <class C, class R, class... A>
struct Traits<R (C::*)(A...) const> {
  static constexpr bool kLambda = false;
  using Sig = R(scoped_refptr<C>, A...);
  using Call = R(A...);
};
template <class S>
struct Traits<OnceCallback<S>> {
  static constexpr bool kLambda = false;
  using Sig = S;
};
template <class F>
struct SigOf {
  using type = typename Traits<F>::Sig;
};
template <class F>
  requires(Traits<F>::kLambda)
struct SigOf<F> {
  using type = typename Traits<decltype(&F::operator())>::Call;
};
template <size_t N, class S>
struct Drop;
template <class R, class... A>
struct Drop<0, R(A...)> {
  using type = R(A...);
};
template <size_t N, class R, class H, class... A>
  requires(N > 0)
struct Drop<N, R(H, A...)> : Drop<N - 1, R(A...)> {};

template <class F, class... A>
decltype(auto) Call(F&& f, A&&... a) {
  if constexpr (requires { std::move(f).Run(std::forward<A>(a)...); }) {
    return std::move(f).Run(std::forward<A>(a)...);
  } else {
    return std::invoke(std::forward<F>(f), std::forward<A>(a)...);
  }
}
// Like the real one, a bound receiver keeps a reference to the object.
template <class T>
auto Hold(T&& t) {
  using D = std::decay_t<T>;
  if constexpr (std::is_pointer_v<D> &&
                requires(D d) { d->AddRef(); }) {
    return scoped_refptr<std::remove_pointer_t<D>>(t);
  } else {
    return D(std::forward<T>(t));
  }
}
template <class F, class... B>
auto BindOnce(F&& f, B&&... b) {
  using S = typename Drop<sizeof...(B), typename SigOf<std::decay_t<F>>::type>::type;
  return OnceCallback<S>(
      [f = std::decay_t<F>(std::forward<F>(f)),
       bound = std::make_tuple(Hold(std::forward<B>(b))...)](
          auto&&... a) mutable -> decltype(auto) {
        return std::apply(
            [&](auto&... held) -> decltype(auto) {
              return Call(std::move(f), std::move(held)...,
                          std::forward<decltype(a)>(a)...);
            },
            bound);
      });
}
template <class F, class... B>
auto BindRepeating(F f, B&&... b) {
  using S = typename Drop<sizeof...(B), typename SigOf<F>::type>::type;
  return RepeatingCallback<S>(
      [f, bound = std::make_tuple(Hold(std::forward<B>(b))...)](
          auto&&... a) -> decltype(auto) {
        return std::apply(
            [&](const auto&... held) -> decltype(auto) {
              return std::invoke(f, held..., std::forward<decltype(a)>(a)...);
            },
            bound);
      });
}

struct SequencedTaskRunner {
  std::deque<OnceClosure> tasks;
  static SequencedTaskRunner* GetCurrentDefault() {
    static SequencedTaskRunner runner;
    return &runner;
  }
  void PostTask(int, OnceClosure task) { tasks.push_back(std::move(task)); }
  void RunUntilIdle() {
    while (!tasks.empty()) {
      OnceClosure task = std::move(tasks.front());
      tasks.pop_front();
      std::move(task).Run();
    }
  }
};

auto Reversed(const auto& v) {
  return std::views::reverse(v);
}

}  // namespace base

struct GURL {};
namespace crx_file {
enum class VerifierFormat { CRX3 };
}

// Declarations from the headers that are not compiled.

#include "components/update_client/update_client_errors.h"

namespace update_client {
enum class ComponentState {};
namespace protocol_request {
constexpr int kEventCrx3 = 3, kEventDownload = 14, kEventAction = 42,
              kEventUnknown = 0;
}
class Unzipper {};
struct UnzipperFactory : base::RefCountedThreadSafe<UnzipperFactory> {
  std::unique_ptr<Unzipper> Create() { return std::make_unique<Unzipper>(); }
};
struct Configurator : base::RefCountedThreadSafe<Configurator> {
  scoped_refptr<UnzipperFactory> GetUnzipperFactory() {
    return base::MakeRefCounted<UnzipperFactory>();
  }
  std::string GetProdId() { return "test"; }
};
struct CrxInstaller : base::RefCountedThreadSafe<CrxInstaller> {
  struct InstallParams {
    std::string run, arguments, server_install_data;
    InstallParams(std::string r, std::string a, std::string d)
        : run(r), arguments(a), server_install_data(d) {}
  };
  struct Result {
    CategorizedError result;
  };
  using ProgressCallback = base::RepeatingCallback<void(int)>;
};
struct CrxDownloader {
  using ProgressCallback = base::RepeatingCallback<void(int64_t, int64_t)>;
};
struct ActionHandler : base::RefCountedThreadSafe<ActionHandler> {
  using Callback = base::OnceCallback<void(bool, int, int)>;
};
}  // namespace update_client

#include "components/update_client/cancellation.cc"
#include "components/update_client/pipeline.cc"

namespace update_client {

ProtocolParser::Data::Data(const Data&) = default;
ProtocolParser::Data::~Data() = default;
ProtocolParser::Operation::Operation() = default;
ProtocolParser::Operation::Operation(const Operation&) = default;
ProtocolParser::Operation& ProtocolParser::Operation::operator=(
    const Operation&) = default;
ProtocolParser::Operation::~Operation() = default;
ProtocolParser::Pipeline::Pipeline() = default;
ProtocolParser::Pipeline::Pipeline(const Pipeline&) = default;
ProtocolParser::Pipeline::~Pipeline() = default;
ProtocolParser::App::App() = default;
ProtocolParser::App::~App() = default;

// Steps that record their calls. Hashes choose the outcome: a download of
// "bad" fails as a hash mismatch, an install of "unsigned" as a bad CRX.

std::vector<std::string> g_log;
std::string g_cached;

using FileCallback =
    base::OnceCallback<void(base::expected<base::FilePath, CategorizedError>)>;

base::OnceClosure Finish(
    FileCallback callback,
    base::expected<base::FilePath, CategorizedError> result) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(std::move(callback), result));
  return base::DoNothing();
}

CrxCache::CrxCache(std::optional<base::FilePath>) {}
CrxCache::~CrxCache() = default;
void CrxCache::GetByHash(
    const std::string& hash,
    base::OnceCallback<void(base::expected<base::FilePath, UnpackerError>)>
        callback) const {
  base::expected<base::FilePath, UnpackerError> result =
      base::unexpected(UnpackerError::kCrxCacheFileNotCached);
  if (hash == g_cached) result = base::FilePath{"cache:" + hash};
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(std::move(callback), result));
}

base::DictValue MakeSimpleOperationEvent(const CategorizedError&,
                                         const int type) {
  base::DictValue event;
  event.Set("type", std::to_string(type));
  return event;
}

base::OnceClosure DownloadOperation(
    scoped_refptr<Configurator>, const std::string&,
    base::RepeatingCallback<int64_t(const base::FilePath&)>, bool,
    const std::vector<GURL>&, int64_t, const std::string& hash,
    base::RepeatingCallback<void(base::DictValue)>,
    base::RepeatingCallback<void(ComponentState)>,
    CrxDownloader::ProgressCallback, const base::FilePath&,
    FileCallback callback) {
  g_log.push_back("download " + hash);
  if (hash == "bad") {
    return Finish(std::move(callback),
                  base::unexpected(CategorizedError{
                      .category = ErrorCategory::kDownload, .code = 1}));
  }
  return Finish(std::move(callback), base::FilePath{hash});
}

base::OnceClosure XzOperation(std::unique_ptr<Unzipper>,
                              base::RepeatingCallback<void(base::DictValue)>,
                              base::RepeatingCallback<void(ComponentState)>,
                              const base::FilePath& in,
                              FileCallback callback) {
  g_log.push_back("xz " + in.path);
  return Finish(std::move(callback), base::FilePath{in.path + "-plain"});
}

base::OnceClosure InstallOperation(
    scoped_refptr<CrxCache>, std::unique_ptr<Unzipper>, crx_file::VerifierFormat,
    const std::string&, const std::string&, const std::string& hash,
    const std::vector<uint8_t>& key, scoped_refptr<CrxInstaller>,
    std::unique_ptr<CrxInstaller::InstallParams>,
    base::RepeatingCallback<void(base::DictValue)>,
    base::RepeatingCallback<void(ComponentState)>, CrxInstaller::ProgressCallback,
    base::OnceCallback<void(const CrxInstaller::Result&)>,
    const base::FilePath& file, FileCallback callback) {
  CHECK(key == std::vector<uint8_t>{7});
  g_log.push_back("install " + hash + " from " + file.path);
  if (hash == "unsigned") {
    return Finish(std::move(callback),
                  base::unexpected(CategorizedError{
                      .category = ErrorCategory::kUnpack, .code = 2}));
  }
  return Finish(std::move(callback), file);
}

base::OnceClosure RunAction(scoped_refptr<ActionHandler>,
                            scoped_refptr<CrxInstaller>,
                            const std::string& file, const std::string&,
                            base::RepeatingCallback<void(base::DictValue)>,
                            base::RepeatingCallback<void(ComponentState)>,
                            ActionHandler::Callback callback) {
  g_log.push_back("run " + file);
  std::move(callback).Run(false, 1, 0);
  return base::DoNothing();
}

using Op = ProtocolParser::Operation;

Op Download(const std::string& hash) {
  Op op;
  op.type = "download";
  op.sha256_out = hash;
  op.size = 10;
  op.urls.resize(1);
  return op;
}
Op Delta(const std::string& type) {
  Op op;
  op.type = type;
  op.sha256_previous = "old";
  op.sha256_out = "new";
  return op;
}
Op Xz() {
  Op op;
  op.type = "xz";
  return op;
}
Op Install(const std::string& hash) {
  Op op;
  op.type = "crx3";
  op.sha256_in = hash;
  return op;
}
Op RunFile(const std::string& path) {
  Op op;
  op.type = "run";
  op.path = path;
  return op;
}

int g_failures = 0;

void Test(const std::string& name,
          const std::vector<std::vector<Op>>& pipelines,
          ErrorCategory want_error,
          const std::vector<std::string>& want_log,
          const std::vector<std::string>& want_events = {},
          const std::string& cached = "",
          bool cancel = false) {
  g_log.clear();
  g_cached = cached;
  std::vector<std::string> events;
  std::vector<ErrorCategory> done;
  ProtocolParser::App app;
  app.status = "ok";
  for (size_t i = 0; i < pipelines.size(); ++i) {
    ProtocolParser::Pipeline pipeline;
    pipeline.pipeline_id = "p" + std::to_string(i);
    pipeline.operations = pipelines[i];
    app.pipelines.push_back(pipeline);
  }
  base::OnceClosure canceller = base::DoNothing();
  MakePipeline(
      base::MakeRefCounted<Configurator>(),
      [](const base::FilePath&) -> int64_t { return 1000; }, false, "session",
      base::MakeRefCounted<CrxCache>(std::nullopt),
      crx_file::VerifierFormat::CRX3, "id", {7}, "",
      base::MakeRefCounted<CrxInstaller>(), base::DoNothing(),
      [&](base::DictValue event) {
        events.push_back(event.values["pipeline_id"] + ":" +
                         event.values["type"]);
      },
      base::DoNothing(), base::DoNothing(), base::DoNothing(),
      base::MakeRefCounted<ActionHandler>(), app,
      [&](base::expected<PipelineStartCallback, CategorizedError> start) {
        CHECK(start.has_value());
        canceller = std::move(start.value()).Run([&](const CategorizedError& e) {
          done.push_back(e.category);
        });
        if (cancel) std::move(canceller).Run();
      });
  base::SequencedTaskRunner::GetCurrentDefault()->RunUntilIdle();
  const bool ok = done == std::vector{want_error} && g_log == want_log &&
                  events == want_events;
  std::cout << (ok ? "PASS " : "FAIL ") << name << std::endl;
  if (!ok) {
    ++g_failures;
    for (ErrorCategory e : done) std::cout << "  done " << int(e) << "\n";
    for (const std::string& s : g_log) std::cout << "  step " << s << "\n";
    for (const std::string& s : events) std::cout << "  event " << s << "\n";
  }
}

}  // namespace update_client

int main() {
  using namespace update_client;
  constexpr auto kNone = ErrorCategory::kNone;
  const std::vector<Op> full = {Download("new"), Install("new")};
  const std::vector<std::string> full_log = {"download new",
                                             "install new from new"};

  Test("full download", {full}, kNone, full_log);
  Test("compressed full download", {{Download("z"), Xz(), Install("new")}},
       kNone, {"download z", "xz z", "install new from z-plain"});
  Test("run step failure does not fail the update",
       {{Download("new"), Install("new"), RunFile("setup")}}, kNone,
       {"download new", "install new from new", "run setup"});
  for (const char* type : {"puff", "zucc", "future"}) {
    // Nothing in the delta pipeline runs, including its download.
    const std::vector<Op> delta = {Download("patch"), Delta(type),
                                   Install("new")};
    Test(std::string(type) + " falls back to the full download", {delta, full},
         kNone, full_log, {"p0:0"});
    Test(std::string(type) + " without a fallback installs nothing", {delta},
         ErrorCategory::kUpdateCheck, {}, {"p0:0"});
  }
  Test("two deltas then the full download",
       {{Delta("puff")}, {Delta("zucc")}, full}, kNone, full_log,
       {"p0:0", "p1:0"});
  Test("a cached CRX is not downloaded again", {full}, kNone,
       {"install new from cache:new"}, {}, "new");
  Test("a download that fails its hash is not installed",
       {{Download("bad"), Install("new")}}, ErrorCategory::kDownload,
       {"download bad"});
  Test("a rejected CRX falls back, then reports the rejection",
       {{Download("a"), Install("unsigned")}, {Download("b"), Install("unsigned")}},
       ErrorCategory::kUnpack,
       {"download a", "install unsigned from a", "download b",
        "install unsigned from b"});
  Test("a download without a hash is refused", {{Download(""), Install("new")}},
       ErrorCategory::kUpdateCheck, {}, {"p0:14"});
  Test("an install without a hash is refused", {{Download("new"), Install("")}},
       ErrorCategory::kUpdateCheck, {}, {"p0:3"});
  Test("cancelling does not start the fallback",
       {{Download("bad"), Install("new")}, full}, ErrorCategory::kDownload,
       {"download bad"}, {}, "", true);
  return g_failures != 0;
}

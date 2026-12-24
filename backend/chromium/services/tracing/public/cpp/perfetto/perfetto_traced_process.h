// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_TRACING_PUBLIC_CPP_PERFETTO_PERFETTO_TRACED_PROCESS_H_
#define SERVICES_TRACING_PUBLIC_CPP_PERFETTO_PERFETTO_TRACED_PROCESS_H_

#include "base/component_export.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/sequence_checker.h"
#include "base/task/sequenced_task_runner.h"
#include "base/trace_event/trace_config.h"
#include "base/trace_event/trace_event.h"
#include "base/tracing/perfetto_task_runner.h"
#include "services/tracing/public/cpp/perfetto/perfetto_tracing_backend.h"
#include "services/tracing/public/mojom/perfetto_service.mojom.h"
#include "third_party/perfetto/include/perfetto/tracing/tracing.h"

namespace base {
class Thread;
namespace trace_event {
class TraceConfig;
}  // namespace trace_event
namespace tracing {
class PerfettoPlatform;
}  // namespace tracing
}  // namespace base

namespace tracing {
namespace mojom {
class TracingService;
}  // namespace mojom

// This represents global process level state that the Perfetto tracing system
// expects to exist. This includes a single base implementation of DataSources
// all implementors should use and the perfetto task runner that should be used
// when talking to the tracing system to prevent deadlocks.
class COMPONENT_EXPORT(TRACING_CPP) PerfettoTracedProcess final {
 public:
  // If not noted otherwise, a DataSourceBase's methods are only called on
  // PerfettoTracedProcess::GetTaskRunner()'s sequence.
  class COMPONENT_EXPORT(TRACING_CPP) DataSourceBase {
   public:
    explicit DataSourceBase(const std::string& name);
    virtual ~DataSourceBase();

    virtual void StartTracingImpl(
        const perfetto::DataSourceConfig& data_source_config);
    virtual void StopTracingImpl(
        base::OnceClosure stop_complete_callback = base::OnceClosure());

    virtual void ClearIncrementalState() {}

    const std::string& name() const { return name_; }

    // By default, data source callbacks (e.g., Start/StopTracingImpl) are
    // called on PerfettoTracedProcess::GetTaskRunner()'s sequence. This method
    // allows overriding that task runner.
    // Note: The task_runner's thread may stop and restart for Linux/ChromeOS
    // sandboxing so the task_runner can change and delayed tasks posted to it
    // may be silently dropped.
    virtual base::SequencedTaskRunner* GetTaskRunner();

    static void ResetTaskRunner(
        scoped_refptr<base::SequencedTaskRunner> task_runner);

   private:
    std::string name_;
  };

  // A proxy that adapts Chrome's DataSourceBase class into a Perfetto
  // DataSource, allowing the former to be registered as a data source in the
  // tracing service and participate in tracing sessions.
  //
  // Any subclass using this proxy should also use
  // PERFETTO_DEFINE_DATA_SOURCE_STATIC_MEMBERS to instantiate the necessary
  // static data members.
  //
  // The subclass should also call DataSourceProxy::Register() with a data
  // source descriptor and a pointer to the DataSourceBase instance in order to
  // hook up the data source with Perfetto. The DataSourceBase instance passed
  // to Register() must have process-lifetime since Perfetto data sources are
  // never unregistered.
  template <typename T>
  class DataSourceProxy : public perfetto::DataSource<DataSourceProxy<T>> {
   public:
    // Create a proxy for a singleton data source instance.
    explicit DataSourceProxy(PerfettoTracedProcess::DataSourceBase*);
    ~DataSourceProxy() override;

    // perfetto::DataSource implementation:
    void OnSetup(const perfetto::DataSourceBase::SetupArgs&) override;
    void OnStart(const perfetto::DataSourceBase::StartArgs&) override;
    void OnStop(const perfetto::DataSourceBase::StopArgs&) override;
    void WillClearIncrementalState(
        const perfetto::DataSourceBase::ClearIncrementalStateArgs&) override;
    bool CanAdoptStartupSession(const perfetto::DataSourceConfig&,
                                const perfetto::DataSourceConfig&) override;

    static constexpr bool kSupportsMultipleInstances = false;

   private:
    const raw_ptr<PerfettoTracedProcess::DataSourceBase> data_source_;
    perfetto::DataSourceConfig data_source_config_;
  };

  // Restarts the trace thread and replaces the task_runner for tracing.
  void RestartThreadInSandbox();

  // Returns the process-wide ptr to the trace thread, returns nullptr if the
  // task_runner for tracing is from the thread-pool.
  static base::Thread* GetTraceThread();

  // Creates the process-wide instance of the PerfettoTracedProcess.
  static PerfettoTracedProcess& MaybeCreateInstance(
      bool will_trace_thread_restart);

  // Returns the process-wide instance of the PerfettoTracedProcess.
  static PerfettoTracedProcess& Get();

  PerfettoTracedProcess(const PerfettoTracedProcess&) = delete;
  PerfettoTracedProcess& operator=(const PerfettoTracedProcess&) = delete;

  // Provide a factory for lazily creating mojo consumer connections to the
  // tracing service. Allows using Perfetto's Client API for recording traces.
  using ConsumerConnectionFactory = mojom::TracingService& (*)();
  void SetConsumerConnectionFactory(ConsumerConnectionFactory,
                                    scoped_refptr<base::SequencedTaskRunner>);

  // Connect the current process to the mojo trace producer API. Depending on
  // the configuration, this will either set up the Perfetto Client API or the
  // legacy TraceLog to become the trace producer for this process.
  void ConnectProducer(mojo::PendingRemote<mojom::PerfettoService>);

  ~PerfettoTracedProcess();

  // Returns the task runner used by any Perfetto service. Can be called on any
  // thread.
  static base::SequencedTaskRunner* GetTaskRunner();

  // Initialize the Perfetto client library (i.e., perfetto::Tracing) for this
  // process.
  // Called on the process's main thread once the thread pool is ready.
  // |is_browser| samples system-wide metrics rather than those of the process.
  void SetupClientLibrary(
      bool is_browser,
      std::optional<uint64_t> process_track_uuid = std::nullopt);

 private:
  friend class base::NoDestructor<PerfettoTracedProcess>;

  // Default constructor would create a dedicated thread for tracing
  explicit PerfettoTracedProcess(bool will_trace_thread_restart);

  std::unique_ptr<base::Thread> trace_process_thread_;
  scoped_refptr<base::SequencedTaskRunner> task_runner_;

  bool will_trace_thread_restart_ = false;

  // Platform implementation for the Perfetto client library.
  std::unique_ptr<base::tracing::PerfettoPlatform> platform_;
  std::unique_ptr<PerfettoTracingBackend> tracing_backend_;

  SEQUENCE_CHECKER(sequence_checker_);
};

template <typename T>
PerfettoTracedProcess::DataSourceProxy<T>::DataSourceProxy(
    PerfettoTracedProcess::DataSourceBase* data_source)
    : data_source_(data_source) {}

template <typename T>
PerfettoTracedProcess::DataSourceProxy<T>::~DataSourceProxy() = default;

template <typename T>
void PerfettoTracedProcess::DataSourceProxy<T>::OnSetup(
    const perfetto::DataSourceBase::SetupArgs& args) {
  data_source_config_ = *args.config;
}

template <typename T>
void PerfettoTracedProcess::DataSourceProxy<T>::OnStart(
    const perfetto::DataSourceBase::StartArgs&) {
  data_source_->GetTaskRunner()->PostTask(
      FROM_HERE,
      base::BindOnce(&PerfettoTracedProcess::DataSourceBase::StartTracingImpl,
                     base::Unretained(data_source_), data_source_config_));
}

template <typename T>
void PerfettoTracedProcess::DataSourceProxy<T>::OnStop(
    const perfetto::DataSourceBase::StopArgs& args) {
  std::function<void()> finish_async_stop = args.HandleStopAsynchronously();
  base::OnceClosure stop_callback = base::BindOnce(
      [](std::function<void()> callback) { callback(); }, finish_async_stop);
  data_source_->GetTaskRunner()->PostTask(
      FROM_HERE,
      base::BindOnce(&PerfettoTracedProcess::DataSourceBase::StopTracingImpl,
                     base::Unretained(data_source_), std::move(stop_callback)));
}

template <typename T>
void PerfettoTracedProcess::DataSourceProxy<T>::WillClearIncrementalState(
    const perfetto::DataSourceBase::ClearIncrementalStateArgs& args) {
  data_source_->ClearIncrementalState();
}

template <typename T>
bool PerfettoTracedProcess::DataSourceProxy<T>::CanAdoptStartupSession(
    const perfetto::DataSourceConfig& startup_config,
    const perfetto::DataSourceConfig& service_config) {
  perfetto::DataSourceConfig startup_config_stripped = startup_config;
  perfetto::DataSourceConfig service_config_stripped = service_config;
  if (startup_config.has_chrome_config() &&
      service_config.has_chrome_config()) {
    base::trace_event::TraceConfig startup_trace_config(
        startup_config.chrome_config().trace_config());
    base::trace_event::TraceConfig service_trace_config(
        service_config.chrome_config().trace_config());
    if (!startup_trace_config.IsEquivalentTo(service_trace_config)) {
      return false;
    }
    *startup_config_stripped.mutable_chrome_config() = {};
    *service_config_stripped.mutable_chrome_config() = {};
  }

  return perfetto::DataSourceBase::CanAdoptStartupSession(
      startup_config_stripped, service_config_stripped);
}

}  // namespace tracing
#endif  // SERVICES_TRACING_PUBLIC_CPP_PERFETTO_PERFETTO_TRACED_PROCESS_H_

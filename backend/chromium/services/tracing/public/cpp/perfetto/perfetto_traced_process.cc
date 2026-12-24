// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "services/tracing/public/cpp/perfetto/perfetto_traced_process.h"

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/metrics/histogram_functions.h"
#include "base/no_destructor.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/threading/thread.h"
#include "base/trace_event/trace_config.h"
#include "base/tracing/perfetto_platform.h"
#include "base/tracing/perfetto_task_runner.h"
#include "build/build_config.h"
#include "services/tracing/public/cpp/perfetto/custom_event_recorder.h"
#include "services/tracing/public/cpp/perfetto/histogram_samples_data_source.h"
#include "services/tracing/public/cpp/perfetto/perfetto_tracing_backend.h"
#include "services/tracing/public/cpp/perfetto/track_name_recorder.h"
#include "services/tracing/public/cpp/system_metrics_sampler.h"
#include "services/tracing/public/cpp/trace_startup.h"
#include "services/tracing/public/mojom/tracing_service.mojom.h"
#include "third_party/perfetto/include/perfetto/tracing/tracing.h"

namespace tracing {
namespace {

PerfettoTracedProcess* g_instance = nullptr;

static scoped_refptr<base::SequencedTaskRunner>& GetDataSourceTaskRunner() {
  static base::NoDestructor<scoped_refptr<base::SequencedTaskRunner>>
      task_runner;
  return *task_runner;
}

void OnPerfettoLogMessage(perfetto::base::LogMessageCallbackArgs args) {
  // Perfetto levels start at 0, base's at -1.
  int severity = static_cast<int>(args.level) - 1;
  ::logging::LogMessage(args.filename, args.line, severity).stream()
      << args.message;
}

}  // namespace

PerfettoTracedProcess::DataSourceBase::DataSourceBase(const std::string& name)
    : name_(name) {
  DCHECK(!name.empty());
}

PerfettoTracedProcess::DataSourceBase::~DataSourceBase() = default;

void PerfettoTracedProcess::DataSourceBase::StartTracingImpl(
    const perfetto::DataSourceConfig& data_source_config) {}

void PerfettoTracedProcess::DataSourceBase::StopTracingImpl(
    base::OnceClosure stop_complete_callback) {
  if (stop_complete_callback)
    std::move(stop_complete_callback).Run();
}

base::SequencedTaskRunner*
PerfettoTracedProcess::DataSourceBase::GetTaskRunner() {
  return GetDataSourceTaskRunner().get();
}

void PerfettoTracedProcess::DataSourceBase::ResetTaskRunner(
    scoped_refptr<base::SequencedTaskRunner> task_runner) {
  GetDataSourceTaskRunner() = task_runner;
}

void PerfettoTracedProcess::RestartThreadInSandbox() {
  CHECK(trace_process_thread_->StartWithOptions(
      base::Thread::Options(base::MessagePumpType::IO, 0)));
  DETACH_FROM_SEQUENCE(sequence_checker_);
  task_runner_ = trace_process_thread_->task_runner();
  platform_->ResetTaskRunner(trace_process_thread_->task_runner());
  DataSourceBase::ResetTaskRunner(trace_process_thread_->task_runner());
  tracing_backend_->DetachFromMuxerSequence();
  CustomEventRecorder::GetInstance()->DetachFromSequence();
  will_trace_thread_restart_ = false;
}

// static
base::Thread* PerfettoTracedProcess::GetTraceThread() {
  return PerfettoTracedProcess::Get().trace_process_thread_.get();
}

// static
PerfettoTracedProcess& PerfettoTracedProcess::MaybeCreateInstance(
    bool will_trace_thread_restart) {
  static base::NoDestructor<PerfettoTracedProcess> traced_process(
      will_trace_thread_restart);
  return *traced_process;
}

// static
PerfettoTracedProcess& PerfettoTracedProcess::Get() {
  CHECK_NE(g_instance, nullptr);
  return *g_instance;
}

PerfettoTracedProcess::PerfettoTracedProcess(bool will_trace_thread_restart)
    : trace_process_thread_(std::make_unique<base::Thread>("PerfettoTrace")),
      task_runner_(trace_process_thread_->StartWithOptions(
                       base::Thread::Options(base::MessagePumpType::IO, 0))
                       ? trace_process_thread_->task_runner()
                       : nullptr),
      will_trace_thread_restart_(will_trace_thread_restart),
      tracing_backend_(std::make_unique<PerfettoTracingBackend>()) {
  base::tracing::PerfettoPlatform::Options options{
      .defer_delayed_tasks = will_trace_thread_restart_};
  platform_ =
      std::make_unique<base::tracing::PerfettoPlatform>(task_runner_, options);
  DETACH_FROM_SEQUENCE(sequence_checker_);
  CHECK_EQ(g_instance, nullptr);
  CHECK(task_runner_);
  g_instance = this;
  GetDataSourceTaskRunner() = task_runner_;
}

PerfettoTracedProcess::~PerfettoTracedProcess() = default;

void PerfettoTracedProcess::SetConsumerConnectionFactory(
    ConsumerConnectionFactory factory,
    scoped_refptr<base::SequencedTaskRunner> task_runner) {
  tracing_backend_->SetConsumerConnectionFactory(factory, task_runner);
}

void PerfettoTracedProcess::ConnectProducer(
    mojo::PendingRemote<mojom::PerfettoService> perfetto_service) {
  tracing_backend_->OnProducerConnected(std::move(perfetto_service));
}

// We never destroy the taskrunner as we may need it for cleanup
// of TraceWriters in TLS, which could happen after the PerfettoTracedProcess
// is deleted.
// static
base::SequencedTaskRunner* PerfettoTracedProcess::GetTaskRunner() {
  return PerfettoTracedProcess::Get().task_runner_.get();
}

void PerfettoTracedProcess::SetupClientLibrary(
    bool is_browser,
    std::optional<uint64_t> process_track_uuid) {
  perfetto::TracingInitArgs init_args;
  init_args.platform = platform_.get();
  init_args.custom_backend = tracing_backend_.get();
  init_args.backends |= perfetto::kCustomBackend;
  init_args.shmem_batch_commits_duration_ms = 1000;
  init_args.shmem_size_hint_kb = 4 * 1024;
  init_args.shmem_direct_patching_enabled = true;
  init_args.use_monotonic_clock = true;
  init_args.disallow_merging_with_system_tracks = true;
  init_args.process_uuid = process_track_uuid;
  // Proxy perfetto log messages into Chrome logs, so they are retained on all
  // platforms. In particular, on Windows, Perfetto's stderr log messages are
  // not reliable.
  init_args.log_message_callback = &OnPerfettoLogMessage;

  base::TimeTicks initialize_start = base::TimeTicks::Now();
  perfetto::Tracing::Initialize(init_args);
  base::UmaHistogramTimes("Tracing.Init.Perfetto.Initialize",
                          base::TimeTicks::Now() - initialize_start);

  base::TrackEvent::Register();
  tracing::HistogramSamplesDataSource::Register();
  // SystemMetricsSampler will be started when enabling
  // kSystemMetricsSourceName.
  tracing::SystemMetricsSampler::Register(/*system_wide=*/is_browser);
  TrackNameRecorder::GetInstance();
  CustomEventRecorder::GetInstance();
}

}  // namespace tracing

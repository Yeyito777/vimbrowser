// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Set GN_ARGUMENTS=--root-pattern=//:vimbrowser_hid_check and
// CEF_TARGET=vimbrowser_hid_check when running scripts/build-chromium-cef.sh.
//
// Nintendo controllers reach the Gamepad API only through the device service's
// HidManager; the other gamepad readers skip them. This plugs a fake Switch Pro
// Controller into the real service and the real Nintendo reader, then asks the
// operating system's own HID back end for its devices.

#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/at_exit.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/message_loop/message_pump_type.h"
#include "base/run_loop.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_executor.h"
#include "base/task/thread_pool/thread_pool_instance.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "device/gamepad/gamepad_pad_state_provider.h"
#include "device/gamepad/nintendo_data_fetcher.h"
#include "mojo/core/embedder/embedder.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/device/device_service.h"
#include "services/device/hid/hid_connection.h"
#include "services/device/hid/hid_device_info.h"
#include "services/device/hid/hid_manager_impl.h"
#include "services/device/hid/hid_service.h"
#include "services/device/public/mojom/device_service.mojom.h"
#include "services/device/public/mojom/hid.mojom.h"

namespace {

#if BUILDFLAG(IS_MAC)
constexpr uint64_t kDeviceId = 123;
#else
constexpr char kDeviceId[] = "123";
#endif

class FakeConnection final : public device::HidConnection {
 public:
  FakeConnection(scoped_refptr<device::HidDeviceInfo> info,
                 std::vector<std::vector<uint8_t>>* writes)
      : HidConnection(std::move(info),
                      /*allow_protected_reports=*/false,
                      /*allow_fido_reports=*/false),
        writes_(writes) {}

 private:
  ~FakeConnection() override = default;

  void PlatformClose() override {}
  void PlatformWrite(scoped_refptr<base::RefCountedBytes> buffer,
                     WriteCallback callback) override {
    writes_->push_back(buffer->as_vector());
    std::move(callback).Run(true);
  }
  void PlatformGetFeatureReport(uint8_t, ReadCallback callback) override {
    std::move(callback).Run(false, nullptr, 0);
  }
  void PlatformSendFeatureReport(scoped_refptr<base::RefCountedBytes>,
                                 WriteCallback callback) override {
    std::move(callback).Run(false);
  }

  const raw_ptr<std::vector<std::vector<uint8_t>>> writes_;
};

class FakeHidService final : public device::HidService {
 public:
  explicit FakeHidService(std::vector<std::vector<uint8_t>>* writes)
      : writes_(writes) {
    FirstEnumerationComplete();
  }

  void Plug(uint16_t vendor, uint16_t product, const std::string& name) {
    auto collection = device::mojom::HidCollectionInfo::New();
    // A gamepad on the generic desktop page, with the reports the pad uses.
    collection->usage = device::mojom::HidUsageAndPage::New(5, 1);
    collection->report_ids = {0x01, 0x10, 0x80, 0x21, 0x30, 0x81};
    AddDevice(base::MakeRefCounted<device::HidDeviceInfo>(
        kDeviceId, "physical", "interface", vendor, product, name,
        /*serial_number=*/"", device::mojom::HidBusType::kHIDBusTypeUSB,
        std::move(collection), /*max_input_report_size=*/63,
        /*max_output_report_size=*/63, /*max_feature_report_size=*/0));
  }

  void Unplug() { RemoveDevice(kDeviceId); }

  void Connect(const std::string& guid,
               bool allow_protected_reports,
               bool allow_fido_reports,
               ConnectCallback callback) override {
    CHECK(!allow_protected_reports);
    CHECK(!allow_fido_reports);
    auto found = devices().find(guid);
    CHECK(found != devices().end());
    std::move(callback).Run(
        base::MakeRefCounted<FakeConnection>(found->second, writes_));
  }

 private:
  base::WeakPtr<HidService> GetWeakPtr() override {
    return weak_factory_.GetWeakPtr();
  }

  const raw_ptr<std::vector<std::vector<uint8_t>>> writes_;
  base::WeakPtrFactory<FakeHidService> weak_factory_{this};
};

class Pads final : public device::GamepadPadStateProvider {
 public:
  void Add(device::GamepadDataFetcher* fetcher) {
    InitializeDataFetcher(fetcher);
  }

 private:
  void DisconnectUnrecognizedGamepad(device::GamepadSource, int) override {}
};

std::unique_ptr<device::DeviceService> StartService(
    mojo::Remote<device::mojom::DeviceService>& remote) {
  return std::make_unique<device::DeviceService>(
      std::make_unique<device::DeviceServiceParams>(),
      remote.BindNewPipeAndPassReceiver());
}

void CheckNintendoController() {
  std::vector<std::vector<uint8_t>> writes;
  auto owned = std::make_unique<FakeHidService>(&writes);
  FakeHidService* hid = owned.get();
  device::HidManagerImpl::SetHidServiceForTesting(std::move(owned));

  mojo::Remote<device::mojom::DeviceService> remote;
  auto service = StartService(remote);
  device::GamepadDataFetcher::SetHidManagerBinder(base::BindRepeating(
      [](mojo::Remote<device::mojom::DeviceService>* service,
         mojo::PendingReceiver<device::mojom::HidManager> receiver) {
        (*service)->BindHidManager(std::move(receiver));
      },
      &remote));

  {
    Pads pads;
    device::NintendoDataFetcher fetcher;
    pads.Add(&fetcher);
    base::RunLoop().RunUntilIdle();
    CHECK(fetcher.GetControllersForTesting().empty());

    // Not a Nintendo controller: left to the other readers.
    hid->Plug(0x1234, 0xabcd, "Other Pad");
    base::RunLoop().RunUntilIdle();
    CHECK(fetcher.GetControllersForTesting().empty());
    CHECK(writes.empty());
    hid->Unplug();

    hid->Plug(0x057e, 0x2009, "Pro Controller");
    base::RunLoop().RunUntilIdle();
    CHECK_EQ(fetcher.GetControllersForTesting().size(), 1u);
    // The reader opened the pad and asked for its address, the first step of
    // the USB start-up.
    CHECK(!writes.empty());
    CHECK_GE(writes[0].size(), 2u);
    CHECK_EQ(writes[0][0], 0x80);
    CHECK_EQ(writes[0][1], 0x01);

    hid->Unplug();
    base::RunLoop().RunUntilIdle();
    CHECK(fetcher.GetControllersForTesting().empty());

    // A pad that is there before the reader starts has to show up as well.
    hid->Plug(0x057e, 0x2009, "Pro Controller");
    device::NintendoDataFetcher late;
    pads.Add(&late);
    base::RunLoop().RunUntilIdle();
    CHECK_EQ(late.GetControllersForTesting().size(), 1u);
  }
  base::RunLoop().RunUntilIdle();
  device::GamepadDataFetcher::SetHidManagerBinder({});
}

// The service must hold on to the request, whatever is plugged in. Without
// udev (some containers) the Linux back end never finishes its first look, so
// silence is reported but only a dropped request fails.
void CheckSystemBackEnd() {
  mojo::Remote<device::mojom::DeviceService> remote;
  auto service = StartService(remote);
  mojo::Remote<device::mojom::HidManager> manager;
  remote->BindHidManager(manager.BindNewPipeAndPassReceiver());

  std::optional<size_t> count;
  bool dropped = false;
  base::RunLoop loop;
  manager.set_disconnect_handler(base::BindOnce(
      [](bool* dropped, base::OnceClosure quit) {
        *dropped = true;
        std::move(quit).Run();
      },
      &dropped, loop.QuitClosure()));
  manager->GetDevices(base::BindOnce(
      [](std::optional<size_t>* count, base::OnceClosure quit,
         std::vector<device::mojom::HidDeviceInfoPtr> devices) {
        *count = devices.size();
        std::move(quit).Run();
      },
      &count, loop.QuitClosure()));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, loop.QuitClosure(), base::Seconds(20));
  loop.Run();
  CHECK(!dropped) << "the device service dropped the HID request";
  if (count) {
    std::printf("system HID devices: %zu\n", *count);
  } else {
    std::puts("SKIP system HID: no answer in 20 s (is udev there?)");
  }
}

}  // namespace

int main(int argc, char** argv) {
  base::AtExitManager cleanup;
  base::CommandLine::Init(argc, argv);
  base::FeatureList::InitInstance("", "");
#if BUILDFLAG(IS_MAC)
  // IOKit reports devices through the main run loop.
  base::SingleThreadTaskExecutor executor(base::MessagePumpType::UI);
#else
  base::SingleThreadTaskExecutor executor;
#endif
  base::ThreadPoolInstance::CreateAndStartWithDefaultParams("hid_check");
  mojo::core::Init();
  CheckNintendoController();
  CheckSystemBackEnd();
  base::RunLoop().RunUntilIdle();
  base::ThreadPoolInstance::Get()->Shutdown();
  std::puts("PASS Nintendo controller through the device service");
}

// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_STATUS_ICONS_STATUS_ICON_MENU_MODEL_H_
#define CHROME_BROWSER_STATUS_ICONS_STATUS_ICON_MENU_MODEL_H_

#include <map>

#include "base/memory/raw_ptr.h"
#include "ui/base/models/image_model.h"
#include "ui/menus/simple_menu_model.h"

namespace gfx {
class Image;
}

// StatusIconMenuModel contains the state of the SimpleMenuModel as well as that
// of its delegate.
class StatusIconMenuModel : public ui::SimpleMenuModel,
                            public ui::SimpleMenuModel::Delegate {
 public:
  class Delegate {
   public:
    // Performs the action associates with the specified command id.
    // The passed |event_flags| are the flags from the event which issued this
    // command and they can be examined to find modifier keys.
    virtual void ExecuteCommand(int command_id, int event_flags) = 0;

   protected:
    virtual ~Delegate() = default;
  };

  // The Delegate can be NULL.
  explicit StatusIconMenuModel(Delegate* delegate);

  StatusIconMenuModel(const StatusIconMenuModel&) = delete;
  StatusIconMenuModel& operator=(const StatusIconMenuModel&) = delete;

  ~StatusIconMenuModel() override;

  // Methods for seting the state of specific command ids.
  void SetCommandIdEnabled(int command_id, bool enabled);

  // Overridden from ui::SimpleMenuModel::Delegate:
  bool IsCommandIdChecked(int command_id) const override;
  bool IsCommandIdEnabled(int command_id) const override;
  bool IsCommandIdVisible(int command_id) const override;
  bool GetAcceleratorForCommandId(int command_id,
                                  ui::Accelerator* accelerator) const override;
  bool IsItemForCommandIdDynamic(int command_id) const override;
  std::u16string GetLabelForCommandId(int command_id) const override;
  ui::ImageModel GetIconForCommandId(int command_id) const override;
  void ExecuteCommand(int command_id, int event_flags) override;

 protected:
  void set_delegate(Delegate* delegate) { delegate_ = delegate; }
  Delegate* delegate() { return delegate_; }

 private:
  struct ItemState;

  // Map the properties to the command id (used as key).
  typedef std::map<int, ItemState> ItemStateMap;

  ItemStateMap item_states_;

  raw_ptr<Delegate, DanglingUntriaged> delegate_;
};

#endif  // CHROME_BROWSER_STATUS_ICONS_STATUS_ICON_MENU_MODEL_H_

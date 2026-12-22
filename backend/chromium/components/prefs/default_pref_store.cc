// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/prefs/default_pref_store.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/no_destructor.h"
#include "base/observer_list.h"

using base::Value;

DefaultPrefStore::DefaultPrefStore() = default;

bool DefaultPrefStore::GetValue(std::string_view key,
                                const Value** result) const {
  if (prefs_.GetValue(key, result)) {
    return true;
  }
  if (!std::ranges::binary_search(shared_empty_strings_, key)) {
    return false;
  }
  if (result) {
    static const base::NoDestructor<Value> empty_string(Value::Type::STRING);
    *result = empty_string.get();
  }
  return true;
}

base::DictValue DefaultPrefStore::GetValues() const {
  auto values = prefs_.AsDict();
  for (auto key : shared_empty_strings_) {
    if (!values.FindByDottedPath(key)) {
      values.SetByDottedPath(key, Value(Value::Type::STRING));
    }
  }
  return values;
}

void DefaultPrefStore::AddObserver(PrefStore::Observer* observer) {
  observers_.AddObserver(observer);
}

void DefaultPrefStore::RemoveObserver(PrefStore::Observer* observer) {
  observers_.RemoveObserver(observer);
}

bool DefaultPrefStore::HasObservers() const {
  return !observers_.empty();
}

void DefaultPrefStore::SetDefaultValue(std::string_view key, Value value) {
  DCHECK(!GetValue(key, nullptr));
  prefs_.SetValue(key, std::move(value));
}

void DefaultPrefStore::ReplaceDefaultValue(std::string_view key, Value value) {
  // Compare with the effective default even if there is no local entry yet.
  const Value* current = nullptr;
  if (GetValue(key, &current) && *current == value) {
    return;
  }
  DCHECK(current);
  if (prefs_.SetValue(key, std::move(value))) {
    observers_.NotifyAllowReentrancy(&PrefStore::Observer::OnPrefValueChanged,
                                     key);
  }
}

void DefaultPrefStore::MaterializeForIteration() const {
  // The public iterators expose stable std::map entries in key order.
  // Preserve both properties without building these nodes for normal reads.
  for (auto key : shared_empty_strings_) {
    if (!std::as_const(prefs_).GetValue(key, nullptr)) {
      prefs_.SetValue(key, Value(Value::Type::STRING));
    }
  }
  shared_empty_strings_ = {};
}

DefaultPrefStore::const_iterator DefaultPrefStore::begin() const {
  MaterializeForIteration();
  return prefs_.begin();
}

DefaultPrefStore::const_iterator DefaultPrefStore::end() const {
  MaterializeForIteration();
  return prefs_.end();
}

DefaultPrefStore::~DefaultPrefStore() = default;

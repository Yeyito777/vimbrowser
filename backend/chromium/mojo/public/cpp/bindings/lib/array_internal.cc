// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/public/cpp/bindings/lib/array_internal.h"

#include <stddef.h>
#include <stdint.h>

#include <sstream>

#include "base/check.h"
#include "base/compiler_specific.h"

namespace mojo {
namespace internal {

std::string MakeMessageWithArrayIndex(const char* message,
                                      size_t size,
                                      size_t index) {
  std::ostringstream stream;
  stream << message << ": array size - " << size << "; index - " << index;
  return stream.str();
}

std::string MakeMessageWithExpectedArraySize(const char* message,
                                             size_t size,
                                             size_t expected_size) {
  std::ostringstream stream;
  stream << message << ": array size - " << size << "; expected size - "
         << expected_size;
  return stream.str();
}

bool ValidateArrayHeaderAndClaimMemory(
    const void* data,
    uint32_t max_num_elements,
    uint32_t (*get_storage_size)(uint32_t num_elements),
    ValidationContext* validation_context,
    const ContainerValidateParams* validate_params) {
  if (!IsAligned(data)) {
    ReportValidationError(validation_context,
                          VALIDATION_ERROR_MISALIGNED_OBJECT);
    return false;
  }
  if (!validation_context->IsValidRange(data, sizeof(ArrayHeader))) {
    ReportValidationError(validation_context,
                          VALIDATION_ERROR_ILLEGAL_MEMORY_RANGE);
    return false;
  }
  const ArrayHeader* header = static_cast<const ArrayHeader*>(data);
  if (header->num_elements > max_num_elements ||
      header->num_bytes < get_storage_size(header->num_elements)) {
    ReportValidationError(validation_context,
                          VALIDATION_ERROR_UNEXPECTED_ARRAY_HEADER);
    return false;
  }
  if (validate_params->expected_num_elements != 0 &&
      header->num_elements != validate_params->expected_num_elements) {
    ReportValidationError(
        validation_context, VALIDATION_ERROR_UNEXPECTED_ARRAY_HEADER,
        MakeMessageWithExpectedArraySize(
            "fixed-size array has wrong number of elements",
            header->num_elements, validate_params->expected_num_elements)
            .c_str());
    return false;
  }
  if (!validation_context->ClaimMemory(data, header->num_bytes)) {
    ReportValidationError(validation_context,
                          VALIDATION_ERROR_ILLEGAL_MEMORY_RANGE);
    return false;
  }
  return true;
}

bool ValidateStructElements(const ArrayHeader* header,
                            const uint64_t* elements,
                            ValidationContext* validation_context,
                            const ContainerValidateParams* validate_params,
                            StructValidator* validate) {
  DCHECK(!validate_params->element_validate_params)
      << "Struct type should not have array validate params";

  for (uint32_t i = 0; i < header->num_elements; ++i) {
    const uint64_t* element = UNSAFE_TODO(elements + i);
    if (!validate_params->element_is_nullable && !*element) {
      ReportValidationError(
          validation_context, VALIDATION_ERROR_UNEXPECTED_NULL_POINTER,
          MakeMessageWithArrayIndex("null in array expecting valid pointers",
                                    header->num_elements, i)
              .c_str());
      return false;
    }
    if (!ValidateStructField(element, kNullableField, validation_context,
                             validate)) {
      return false;
    }
  }
  return true;
}

bool ValidateContainerElements(const ArrayHeader* header,
                               const uint64_t* elements,
                               ValidationContext* validation_context,
                               const ContainerValidateParams* validate_params,
                               ContainerValidator* validate) {
  for (uint32_t i = 0; i < header->num_elements; ++i) {
    const uint64_t* element = UNSAFE_TODO(elements + i);
    if (!validate_params->element_is_nullable && !*element) {
      ReportValidationError(
          validation_context, VALIDATION_ERROR_UNEXPECTED_NULL_POINTER,
          MakeMessageWithArrayIndex("null in array expecting valid pointers",
                                    header->num_elements, i)
              .c_str());
      return false;
    }
    if (!ValidateContainerField(element, kNullableField, validation_context,
                                validate_params->element_validate_params,
                                validate)) {
      return false;
    }
  }
  return true;
}

bool ValidateUnionElements(const ArrayHeader* header,
                           const void* elements,
                           ValidationContext* validation_context,
                           const ContainerValidateParams* validate_params,
                           UnionValidator* validate) {
  for (uint32_t i = 0; i < header->num_elements; ++i) {
    const void* element = UNSAFE_TODO(static_cast<const char*>(elements) +
                                      size_t{kUnionDataSize} * i);
    // Unions start with their size, which is zero for a null union.
    if (!validate_params->element_is_nullable &&
        !*static_cast<const uint32_t*>(element)) {
      ReportValidationError(
          validation_context, VALIDATION_ERROR_UNEXPECTED_NULL_POINTER,
          MakeMessageWithArrayIndex("null in array expecting valid unions",
                                    header->num_elements, i)
              .c_str());
      return false;
    }
    if (!ValidateInlinedUnionField(element, kNullableField, validation_context,
                                   validate)) {
      return false;
    }
  }
  return true;
}

ArrayDataTraits<bool>::BitRef::~BitRef() {}

ArrayDataTraits<bool>::BitRef::BitRef(uint8_t* storage, uint8_t mask)
    : storage_(storage), mask_(mask) {}

ArrayDataTraits<bool>::BitRef& ArrayDataTraits<bool>::BitRef::operator=(
    bool value) {
  if (value) {
    *storage_ |= mask_;
  } else {
    *storage_ &= ~mask_;
  }
  return *this;
}

ArrayDataTraits<bool>::BitRef& ArrayDataTraits<bool>::BitRef::operator=(
    const BitRef& value) {
  return (*this) = static_cast<bool>(value);
}

ArrayDataTraits<bool>::BitRef::operator bool() const {
  return (*storage_ & mask_) != 0;
}

}  // namespace internal
}  // namespace mojo

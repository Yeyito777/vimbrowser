// Copyright 2026 The vimbrowser Authors. All rights reserved.

#ifndef MOJO_PUBLIC_CPP_BINDINGS_LIB_RESPONSE_DISPATCHER_H_
#define MOJO_PUBLIC_CPP_BINDINGS_LIB_RESPONSE_DISPATCHER_H_

#include <memory>
#include <utility>

#include "base/compiler_specific.h"
#include "mojo/public/cpp/bindings/message.h"

namespace mojo::internal {

// Runs a caller's callback with the response to its request. Generated code
// provides one `Dispatch` function for each method. Methods whose callbacks
// have the same type share this class.
template <typename Callback>
class ResponseDispatcher final : public MessageReceiver {
 public:
  // Deserializes `message` and runs `callback`, unless it is null. Returns
  // false after reporting an error for a message which doesn't deserialize.
  using Dispatch = bool (*)(Message* message, Callback& callback);

  ResponseDispatcher(Dispatch dispatch, Callback callback)
      : dispatch_(dispatch), callback_(std::move(callback)) {}

  ResponseDispatcher(const ResponseDispatcher&) = delete;
  ResponseDispatcher& operator=(const ResponseDispatcher&) = delete;

  // MessageReceiver:
  bool Accept(Message* message) override {
    return dispatch_(message, callback_);
  }

 private:
  const Dispatch dispatch_;
  Callback callback_;
};

// Allocates the above. Out of line since every method with a response calls it.
template <typename Callback>
NOINLINE std::unique_ptr<MessageReceiver> MakeResponseDispatcher(
    typename ResponseDispatcher<Callback>::Dispatch dispatch,
    Callback callback) {
  return std::make_unique<ResponseDispatcher<Callback>>(dispatch,
                                                        std::move(callback));
}

}  // namespace mojo::internal

#endif  // MOJO_PUBLIC_CPP_BINDINGS_LIB_RESPONSE_DISPATCHER_H_

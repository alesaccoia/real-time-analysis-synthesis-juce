#pragma once
// Optional second backend (SPEC section 3): Essentia's own SMS algorithms behind IModel.
#include "models/IModel.h"

namespace sms::essentia_backend {

// ids: "sine", "spr", "sps"; nullptr when not supported
std::unique_ptr<IModel> createModel (const std::string& id);
bool supports (const std::string& id);
// Parameters of our schema that the Essentia algorithms do not use
std::string ignoredParamsNote();

} // namespace sms::essentia_backend

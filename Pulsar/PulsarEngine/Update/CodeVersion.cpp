#include <Update/CodeVersion.hpp>

namespace Pulsar {
namespace Update {
//In a file of its own: whoever reads it can't know its value while compiling
const volatile CodeVersion codeVersion = { { 'L', 'u', 'm', 'B', 'e', 't', 'a', 'V', 'e', 'r', 's', 'i', 'o', 'n', ':', ' ' }, 0, "" };
}//namespace Update
}//namespace Pulsar

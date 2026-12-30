#include "CurlInit.hpp"
#include <curl/curl.h>
#include <mutex>

namespace cove {

void ensureCurlInitialized() {
    static std::once_flag curlInitFlag;
    std::call_once(curlInitFlag, []() {
        curl_global_init(CURL_GLOBAL_DEFAULT);
    });
}

} // namespace cove

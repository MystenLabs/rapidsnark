#include "proverapi.hpp"
#include "nlohmann/json.hpp"
#include "logger.hpp"
#include <atomic>
#include <chrono>
#include <sstream>

using namespace Pistache;
using json = nlohmann::json;

void ProverAPI::postInput(const Rest::Request& request, Http::ResponseWriter response) {
    static std::atomic<uint64_t> next_request_id{0};
    static std::atomic<int> in_flight{0};

    const auto id = next_request_id.fetch_add(1, std::memory_order_relaxed) + 1;

    // Try to acquire semaphore - reject immediately if at capacity
    if (!request_limit.try_acquire()) {
        std::string log_msg_capacity = "Server at capacity, rejecting request id=" + std::to_string(id) + " version=" + prover.getVersion();
        LOG_INFO(log_msg_capacity);
        response.send(Http::Code::Service_Unavailable,
                     "Server at capacity, please retry later",
                     MIME(Text, Plain));
        return;
    }

    const int in_flight_now = in_flight.fetch_add(1, std::memory_order_relaxed) + 1;
    std::string log_msg_accept = "Accepted request id=" + std::to_string(id) + " in_flight=" + std::to_string(in_flight_now) + " version=" + prover.getVersion();
    LOG_INFO(log_msg_accept);

    // Start timing the request
    auto request_start = std::chrono::steady_clock::now();

    bool success = true;
    try {
        // Generate proof
        json j;
        {
            SemaphoreReleaseGuard guard(request_limit);
            j = prover.startProve(request.body());
        }
        LOG_DEBUG(j.dump().c_str());

        response.send(Http::Code::Ok, j.dump(), MIME(Application, Json));

    } catch (const std::exception& e) {
        success = false;
        auto errString = e.what();
        std::string log_msg_error = "Request id=" + std::to_string(id) + " error: " + errString + " version=" + prover.getVersion();
        LOG_ERROR(log_msg_error);
        response.send(Http::Code::Bad_Request, errString);
    }

    // Log e2e timing
    auto request_end = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
        request_end - request_start).count();

    const int in_flight_after = in_flight.fetch_sub(1, std::memory_order_relaxed) - 1;

    std::ostringstream oss;
    oss << "Request id=" << id << " " << (success ? "completed" : "failed")
        << " in " << duration << "ms"
        << " in_flight=" << in_flight_after
        << " version=" << prover.getVersion();
    std::string log_msg = oss.str();
    LOG_INFO(log_msg);
}

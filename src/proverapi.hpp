#ifndef PROVERAPI_HPP
#define PROVERAPI_HPP

#include <pistache/router.h>
#include <pistache/endpoint.h>
#include <semaphore>
#include <string>
#include "singleprover.hpp"

using namespace Pistache;

// Maximum number of concurrent proof requests allowed.
//
// Rationale: proof generation is effectively serialized by a mutex in SingleProver::prove().
// With FE timing out around 15s and typical timings of ~0.8s witness + ~2s proof per request,
// we cap in-flight work to keep the queueing tail within the FE timeout under moderate variance.
constexpr int DEFAULT_MAX_CONCURRENT_REQUESTS = 6;

// RAII guard for releasing an acquired semaphore on scope exit
class SemaphoreReleaseGuard {
    std::counting_semaphore<DEFAULT_MAX_CONCURRENT_REQUESTS>& sem;

public:
    explicit SemaphoreReleaseGuard(std::counting_semaphore<DEFAULT_MAX_CONCURRENT_REQUESTS>& s)
        : sem(s) {}

    ~SemaphoreReleaseGuard() {
        sem.release();
    }

    // Prevent copying
    SemaphoreReleaseGuard(const SemaphoreReleaseGuard&) = delete;
    SemaphoreReleaseGuard& operator=(const SemaphoreReleaseGuard&) = delete;
};

class ProverAPI {
    SingleProver& prover;

    // Limit concurrent proof requests to prevent DoS attacks.
    // All routes share one limit, as all provers share one lock.
    static inline std::counting_semaphore<DEFAULT_MAX_CONCURRENT_REQUESTS> request_limit{DEFAULT_MAX_CONCURRENT_REQUESTS};

public:
    explicit ProverAPI(SingleProver& _prover)
        : prover(_prover) {}

    void postInput(const Rest::Request& request, Http::ResponseWriter response);
};

#endif // PROVERAPI_HPP

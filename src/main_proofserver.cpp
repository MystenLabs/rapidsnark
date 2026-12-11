#include <cstdlib> // for getenv
#include <memory>
#include <string>
#include <pistache/router.h>
#include <pistache/endpoint.h>
#include "proverapi.hpp"
#include "singleprover.hpp"
#include "logger.hpp"

using namespace CPlusPlusLogging;
using namespace Pistache;
using namespace Pistache::Rest;

void printUsage() {
    std::cerr << "Invalid usage\n";
    std::cerr << "Set ZKEY and WITNESS_BINARIES to serve zkLogin v1 at POST /input.\n";
    std::cerr << "To also serve zkLogin v2 at POST /v2/input, set ZKEY_V2 and WITNESS_GRAPH_V2.\n";
    std::cerr << "Then call ./proverServer with no arguments.\n";
}

// Returns the value of an environment variable, or "" if it is not set.
std::string readEnv(const char *name) {
    const char *value = getenv(name);
    return value == nullptr ? "" : value;
}

int main(int argc, char **argv) {
    Logger::getInstance()->enableConsoleLogging();
    Logger::getInstance()->updateLogLevel(LOG_LEVEL_INFO);
    LOG_INFO("Initializing server...");

    int port = 8080;
    if (const char* p = getenv("PORT")) {
        port = std::atoi(p);
        if (port <= 0) {
            std::cerr << "Invalid PORT env var: " << p << "\n";
            return -1;
        }
    }

    if (argc != 1) {
        printUsage();
        return -1;
    }

    // v1: the zkey file, e.g., "/app/zkLogin.zkey", and the folder with the
    // witness binaries `zkLogin` and `zkLogin.dat`.
    std::string zkeyFilePath = readEnv("ZKEY");
    std::string binariesFolderPath = readEnv("WITNESS_BINARIES");
    // v2 (optional): the zkey file and the circom-witnesscalc graph file, e.g., "/app/zkLogin.bin".
    std::string zkeyV2FilePath = readEnv("ZKEY_V2");
    std::string graphV2FilePath = readEnv("WITNESS_GRAPH_V2");

    if (zkeyFilePath.empty() || binariesFolderPath.empty()) {
        printUsage();
        return -1;
    }
    if (zkeyV2FilePath.empty() != graphV2FilePath.empty()) {
        std::cerr << "Set both ZKEY_V2 and WITNESS_GRAPH_V2, or neither\n";
        return -1;
    }

    // TODO: Let v1 also use a circom-witnesscalc graph (`WITNESS_GRAPH`).
    // Then remove WitnessMode::Binary.
    SingleProver proverV1(zkeyFilePath, binariesFolderPath, WitnessMode::Binary, "1");
    ProverAPI proverAPIV1(proverV1);

    std::unique_ptr<SingleProver> proverV2;
    std::unique_ptr<ProverAPI> proverAPIV2;
    if (!zkeyV2FilePath.empty()) {
        proverV2 = std::make_unique<SingleProver>(zkeyV2FilePath, graphV2FilePath, WitnessMode::Graph, "2");
        proverAPIV2 = std::make_unique<ProverAPI>(*proverV2);
    }

    Address addr(Ipv4::any(), Port(port));

    const auto processor_count = std::thread::hardware_concurrency();
    std::ostringstream oss;
    oss << processor_count << " concurrent threads are supported";
    std::string numThreadsMsg = oss.str();
    LOG_INFO(numThreadsMsg);

    auto opts = Http::Endpoint::options().threads(processor_count).maxRequestSize(128000000);
    Http::Endpoint server(addr);
    server.init(opts);
    Router router;
    Routes::Post(router, "/input", Routes::bind(&ProverAPI::postInput, &proverAPIV1));
    if (proverAPIV2) {
        Routes::Post(router, "/v2/input", Routes::bind(&ProverAPI::postInput, proverAPIV2.get()));
        LOG_INFO("Serving zkLogin v1 at /input and v2 at /v2/input");
    } else {
        LOG_INFO("Serving zkLogin v1 at /input. ZKEY_V2 and WITNESS_GRAPH_V2 are not set, so /v2/input is off");
    }
    server.setHandler(router.handler());
    std::string serverReady("Server ready on port " + std::to_string(port) + "...");
    LOG_INFO(serverReady);
    server.serve();
}

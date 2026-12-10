#include <cstdlib> // for getenv
#include <memory>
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
    std::cerr << "Either use command line args: ./proverServer <zkLogin.zkey> <path_to_graph.bin>\n";
    std::cerr << "Or set ZKEY and WITNESS_GRAPH env variables and call ./proverServer\n";
    std::cerr << "This serves zkLogin v1 at POST /input. To also serve zkLogin v2 at POST /v2/input,\n";
    std::cerr << "set ZKEY_V2 and WITNESS_GRAPH_V2.\n";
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

    // The path to the zkey file, e.g., "/app/zkLogin.zkey"
    std::string zkeyFilePath;
    // The path to the circom-witnesscalc graph binary, e.g., "/app/zkLogin.bin"
    std::string graphFilePath;

    if (argc == 3) {
        zkeyFilePath = argv[1];
        graphFilePath = argv[2];
    } else if (argc == 1) {
        LOG_INFO("Reading from environment variables ZKEY and WITNESS_GRAPH");
        if (const char* x = getenv("ZKEY")) {
            zkeyFilePath = x;
        } else {
            printUsage();
            return -1;
        }

        if (const char* x = getenv("WITNESS_GRAPH")) {
            graphFilePath = x;
        } else {
            printUsage();
            return -1;
        }
    } else {
        printUsage();
        return -1;
    }

    // zkLogin v2 (optional): the zkey file and the graph file.
    const char* zkeyV2 = getenv("ZKEY_V2");
    const char* graphV2 = getenv("WITNESS_GRAPH_V2");
    if ((zkeyV2 == nullptr) != (graphV2 == nullptr)) {
        std::cerr << "Set both ZKEY_V2 and WITNESS_GRAPH_V2, or neither\n";
        return -1;
    }

    SingleProver prover(zkeyFilePath, graphFilePath, "1");
    ProverAPI proverAPI(prover);

    std::unique_ptr<SingleProver> proverV2;
    std::unique_ptr<ProverAPI> proverAPIV2;
    if (zkeyV2 != nullptr) {
        proverV2 = std::make_unique<SingleProver>(zkeyV2, graphV2, "2");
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
    Routes::Post(router, "/input", Routes::bind(&ProverAPI::postInput, &proverAPI));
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

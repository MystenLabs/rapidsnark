#include <cstdlib>
#include <fstream>
#include <unistd.h>

#include <singleprover.hpp>
#include "fr.hpp"

#include "logger.hpp"
#include "wtns_utils.hpp"

extern "C" {
#include "graph_witness.h"
}

SingleProver::SingleProver(std::string zkeyFilePath, std::string witnessPath, WitnessMode mode, std::string _version)
    : witnessMode(mode), version(std::move(_version)) {
    LOG_INFO("SingleProver::SingleProver begin");
    auto t0 = std::chrono::steady_clock::now();

    if (witnessMode == WitnessMode::Binary) {
        witnessBinaryFilePath = witnessPath + "/zkLogin";
        std::string witnessDatFilePath = witnessPath + "/zkLogin.dat";

        // Check if all the files exist
        std::ifstream file1(witnessBinaryFilePath.c_str());
        if (! file1.good()) {
            throw std::invalid_argument("cannot find the file zkLogin at " + witnessBinaryFilePath);
        }

        std::ifstream file2(witnessDatFilePath.c_str());
        if (! file2.good()) {
            throw std::invalid_argument("cannot find the file zkLogin.dat at " + witnessDatFilePath);
        }
    } else {
        std::ifstream graphFile(witnessPath, std::ios::binary | std::ios::ate);
        if (! graphFile.good()) {
            throw std::invalid_argument("cannot find the witness graph file at " + witnessPath);
        }
        std::streamsize graphSize = graphFile.tellg();
        graphFile.seekg(0, std::ios::beg);
        graphData.resize(graphSize);
        if (! graphFile.read(reinterpret_cast<char*>(graphData.data()), graphSize)) {
            throw std::runtime_error("failed to read witness graph file at " + witnessPath);
        }
    }

    std::ifstream file3(zkeyFilePath.c_str());
    if (! file3.good()) {
        throw std::invalid_argument("cannot find the zkey file at " + zkeyFilePath);
    }

    mpz_init(altBbn128r);
    mpz_set_str(altBbn128r, "21888242871839275222246405745257275088548364400416034343698204186575808495617", 10);

    zKey = BinFileUtils::openExisting(zkeyFilePath, "zkey", 1);
    zkHeader = ZKeyUtils::loadHeader(zKey.get());

    std::string proofStr;
    if (mpz_cmp(zkHeader->rPrime, altBbn128r) != 0) {
        throw std::invalid_argument("zkey curve not supported" );
    }

    prover = Groth16::makeProver<AltBn128::Engine>(
        zkHeader->nVars,
        zkHeader->nPublic,
        zkHeader->domainSize,
        zkHeader->nCoefs,
        zkHeader->vk_alpha1,
        zkHeader->vk_beta1,
        zkHeader->vk_beta2,
        zkHeader->vk_delta1,
        zkHeader->vk_delta2,
        zKey->getSectionData(4),    // Coefs
        zKey->getSectionData(5),    // pointsA
        zKey->getSectionData(6),    // pointsB1
        zKey->getSectionData(7),    // pointsB2
        zKey->getSectionData(8),    // pointsC
        zKey->getSectionData(9)     // pointsH1
    );

    auto t1 = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    std::string witnessKind(witnessMode == WitnessMode::Binary ? "binary" : "graph");
    std::string output("SingleProver::SingleProver initialized from zkey and witness " + witnessKind + " in " + std::to_string(duration) + "ms version=" + version);
    LOG_INFO(output);
}

SingleProver::~SingleProver()
{
    mpz_clear(altBbn128r);
}

// Function to generate a unique temporary file name
std::string generateTempFileName() {
    char templateName[] = "/tmp/zklogin_XXXXXX";
    int fd;
    if ((fd = mkstemp(templateName)) == -1) {
        throw std::runtime_error("Failed to create a unique temporary file name");
    }
    close(fd);
    return templateName;
}

json SingleProver::startProve(std::string input)
{
    LOG_INFO("SingleProver::startProve begin");

    auto t0 = std::chrono::steady_clock::now();
    LOG_DEBUG(input);

    auto wtns = witnessMode == WitnessMode::Binary
        ? calcWitnessWithBinary(input)
        : calcWitnessWithGraph(input);
    auto wtnsHeader = WtnsUtils::loadHeader(wtns.get());
    if (mpz_cmp(wtnsHeader->prime, altBbn128r) != 0) {
        throw std::invalid_argument("Different wtns curve");
    }

    AltBn128::FrElement *wtnsData = (AltBn128::FrElement *)wtns->getSectionData(2);
    auto t1 = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    std::string output("Witness generation finished in " + std::to_string(duration) + "ms version=" + version);
    LOG_INFO(output);

    return prove(wtnsData)->toJson();
}

// Writes the input to a file, runs the witness binary on it, and reads the witness file.
std::unique_ptr<BinFileUtils::BinFile> SingleProver::calcWitnessWithBinary(const std::string &input) {
    json j = json::parse(input);
    std::string inputFileName = generateTempFileName();
    std::ofstream file(inputFileName);
    file << j;
    file.close();

    std::string witnessFileName = generateTempFileName();
    std::string command(witnessBinaryFilePath + " " + inputFileName + " " + witnessFileName);
    LOG_INFO(command);

    int returnCode = std::system(command.c_str());
    // The input file holds user data, so remove it before any error.
    unlink(inputFileName.c_str());
    if (returnCode != 0) {
        unlink(witnessFileName.c_str());
        LOG_INFO("Unexpected returnCode");
        auto str = std::to_string(returnCode);
        LOG_INFO(str);
        throw std::invalid_argument("Witness generation failed: check the inputs");
    }

    auto wtns = BinFileUtils::openExisting(witnessFileName, "wtns", 2);
    unlink(witnessFileName.c_str());

    return wtns;
}

// Computes the witness in memory with the circom-witnesscalc graph.
std::unique_ptr<BinFileUtils::BinFile> SingleProver::calcWitnessWithGraph(const std::string &input) {
    void *wtnsBuffer = nullptr;
    size_t wtnsLen = 0;
    gw_status_t status = {OK, nullptr};

    int rc = gw_calc_witness(
        input.c_str(),
        graphData.data(), graphData.size(),
        &wtnsBuffer, &wtnsLen,
        &status);

    // Note: v0.3.0 of circom-witnesscalc sets status.error_msg on both success
    // and failure (see lib.rs line 127), so we rely on rc and always free.
    if (rc != 0) {
        std::string msg = "Witness generation failed";
        if (status.error_msg != nullptr) {
            msg += ": ";
            msg += status.error_msg;
        }
        gw_free_status(&status);
        throw std::invalid_argument(msg);
    }
    gw_free_status(&status);

    auto wtns = BinFileUtils::openFromBuffer(wtnsBuffer, wtnsLen, "wtns", 2);
    free(wtnsBuffer);
    return wtns;
}

std::unique_ptr<Groth16::Proof<AltBn128::Engine>> SingleProver::prove(AltBn128::FrElement *wtnsData) {
    // The mutex is set because the performance of prover->prove degrades significantly
    //  when multiple instances are run in parallel.
    auto t_lock0 = std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> guard(mtx);
    auto t_lock1 = std::chrono::steady_clock::now();

    auto lock_wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t_lock1 - t_lock0).count();
    std::string log_msg = "SingleProver::prove mutex wait " + std::to_string(lock_wait_ms) + "ms version=" + version;
    LOG_INFO(log_msg);
    LOG_INFO("SingleProver::prove begin");

    auto t1 = std::chrono::steady_clock::now();
    auto proof = prover->prove(wtnsData);
    auto t2 = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count();
    std::string output = "Proof generation finished in " + std::to_string(duration) + "ms version=" + version;
    LOG_INFO(output);
    return proof;
}

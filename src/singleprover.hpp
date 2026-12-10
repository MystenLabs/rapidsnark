#ifndef SINGLEPROVER_H
#define SINGLEPROVER_H

#include <mutex>
#include <string>
#include <vector>

#include "alt_bn128.hpp"
#include "groth16.hpp"
#include "zkey_utils.hpp"

// How a prover computes the witness.
enum class WitnessMode {
    // Run the circom C++ witness binary. zkLogin v1 uses this mode.
    Binary,
    // Use the circom-witnesscalc graph. zkLogin v2 uses this mode.
    Graph,
};

/**
 * One-shot prover server
 *
 * 1. At server initialization, it reads a zkey file and the witness generator
 *    (see WitnessMode), and instantiates a prover.
 * 2. During its run, it receives a JSON input file
 *      2a) First it computes a witness
 *      2b) Next it generates the ZKP
 */
class SingleProver {

    WitnessMode witnessMode;
    // The zkLogin version of this prover, for the logs.
    std::string version;
    // Binary mode: the path of the witness binary `zkLogin`.
    std::string witnessBinaryFilePath;
    // Graph mode: the contents of the witness graph file.
    std::vector<uint8_t> graphData;
    mpz_t altBbn128r;
    std::unique_ptr<Groth16::Prover<AltBn128::Engine> > prover;
    std::unique_ptr<ZKeyUtils::Header> zkHeader;
    std::unique_ptr<BinFileUtils::BinFile> zKey;
    // All provers share one lock, so the server runs only one proof at a time.
    static inline std::mutex mtx;

    std::unique_ptr<BinFileUtils::BinFile> calcWitnessWithBinary(const std::string &input);
    std::unique_ptr<BinFileUtils::BinFile> calcWitnessWithGraph(const std::string &input);
    std::unique_ptr<Groth16::Proof<AltBn128::Engine>> prove(AltBn128::FrElement *wtnsData);

public:
    // `witnessPath` is the folder with `zkLogin` and `zkLogin.dat` in Binary mode,
    // and the graph file in Graph mode.
    SingleProver(std::string zkeyFilePath, std::string witnessPath, WitnessMode mode, std::string version);
    ~SingleProver();
    json startProve(std::string input);
    const std::string &getVersion() const { return version; }
};

#endif // SINGLEPROVER_H

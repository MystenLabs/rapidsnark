# rapidsnark

rapid snark is a zkSnark proof generation written in C++ and intel assembly. That generates proofs created in [circom](https://github.com/iden3/circom) and [snarkjs](https://github.com/iden3/snarkjs) very fast.

## Dependencies

You should have installed gcc, cmake, libsodium, and gmp (development).

The prover server also links against [circom-witnesscalc](https://github.com/iden3/circom-witnesscalc)
for the zkLogin v2 witness generation, which is built from the submodule under `depends/circom-witnesscalc`
using `cargo`. Install Rust (https://rustup.rs) if you don't already have it.

In ubuntu:

````
sudo apt-get install build-essential cmake libgmp-dev libsodium-dev nasm
````

## Compile prover in standalone mode

````sh
npm install
git submodule init
git submodule update
npx task createFieldSources
npx task buildProver
````

## Compile prover in server mode

````sh
npm install
git submodule init
git submodule update
npx task createFieldSources
npx task buildPistache
npx task buildWitnesscalc
npx task buildProverServer
````

Or use the build script:

````sh
./tests/build_server.sh
````

## Building proof

You have a full prover compiled in the build directory.

So you can replace snarkjs command:

````sh
snarkjs groth16 prove <circuit.zkey> <witness.wtns> <proof.json> <public.json>
````

by this one
````sh
./build/prover <circuit.zkey> <witness.wtns> <proof.json> <public.json>
````

Note that the first two arguments are the input files whereas the last two correspond to the output files. It takes the zkey (`circuit.zkey`) and a witness (`witness.wtns`) as inputs, and outputs a proof (`proof.json`) and the public inputs (`public.json`).

## Launch prover in server mode

In server mode, the prover also computes the witness for each request. One
server can serve two zkLogin versions, and each version has its own zkey and
its own witness generator:

| Version | Route | Witness generator | Environment variables |
|---|---|---|---|
| v1 (required) | `POST /input` | the circom C++ witness binaries `zkLogin` and `zkLogin.dat` | `ZKEY`, `WITNESS_BINARIES` (the folder with the two files) |
| v2 (optional) | `POST /v2/input` | a [circom-witnesscalc](https://github.com/iden3/circom-witnesscalc) graph binary (`.bin`) | `ZKEY_V2`, `WITNESS_GRAPH_V2` |

If `ZKEY_V2` and `WITNESS_GRAPH_V2` are not set, the server does not serve
`/v2/input`. If only one of them is set, the server does not start. `PORT` sets
the port (default 8080).

Both routes share one lock and one request limit:
- Only one Groth16 proof runs at a time. Witness computations can run in parallel.
- The server accepts at most 6 requests at a time, for both routes together. It
  rejects more requests with HTTP 503.

To make the v1 witness binaries for `circuit.circom`, compile the circuit to C++
with [circom](https://docs.circom.io/getting-started/computing-the-witness/),
then build them:

````sh
circom circuit.circom --c
cd circuit_cpp && make
````

Rename the two outputs to `zkLogin` and `zkLogin.dat`.

If your circuit's name is `circuit.circom`, generate the graph binary with:

````sh
build-circuit circuit.circom circuit.bin -l <libs>
````

(`build-circuit` is shipped with circom-witnesscalc.)

Then set the environment variables and run
````sh
./build/proverServer
````

Or use the server management scripts:

````sh
# Start server
./tests/start_server.sh

# Stop server
./tests/stop_server.sh
````

Note 1: Compared to [iden3's rapidsnark server](https://github.com/iden3/rapidsnark), ours is simpler. Their server was designed to work with multiple zkeys, but ours handles at most two (one per zkLogin version). However, we found their code to be buggy in how it handles multiple simultaneous requests.

Note 2: Be careful when setting the log level, e.g., DEBUG logs could contain PII. The default is set to INFO.

## Testing

The `tests/` directory contains automated tests for the prover server:

````sh
# Build and run all tests
./tests/build_server.sh
./tests/run_all_tests.sh

# Or run tests individually
./tests/start_server.sh
./tests/test_basic.sh
./tests/test_dos_protection.sh
./tests/stop_server.sh
````

See [tests/README.md](tests/README.md) for detailed documentation.

## Benchmark

This prover uses intel assembly with ADX extensions and parallelizes as much as it can the proof generation.

The prover is much faster that snarkjs and faster than bellman.

[TODO] Some comparation tests should be done.


## License

rapidsnark is part of the iden3 project copyright 2021 0KIMS association and published with GPL-3 license. Please check the COPYING file for more details.

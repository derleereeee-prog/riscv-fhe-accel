# MNIST linear layers on the frozen CHAM/RVV configuration

The MNIST entry shares the frozen CHAM source and model in this checkout. Run `python3 reproduce.py --assets /path/to/assets --check-only` for the original inventory and the entry below for the MNIST extension. Python 3.11 or later is required.

```sh
python3 analysis/network_application/reproduce_mnist.py check --assets /path/to/assets
python3 analysis/network_application/reproduce_mnist.py qemu --assets /path/to/assets --layer 1 --output layer1-qemu
python3 analysis/network_application/reproduce_mnist.py preflight --assets /path/to/assets --layer 1 --output layer1-preflight --gem5 /path/to/repaired/gem5.opt
python3 analysis/network_application/reproduce_mnist.py measure --assets /path/to/assets --layer 1 --output layer1-measure --gem5 /path/to/repaired/gem5.opt
```

Run `chmod +x /path/to/assets/mnist/bin/allopt` if the asset transfer does not preserve UNIX modes. Each invocation uses a fresh output directory. Layers 1, 2 and 3 are 64×784, 64×64 and 10×64. Measurement runs one layer, using the same QEMU guest checks and model-instantiation checks as the preceding commands. Historical single-layer runs took approximately 9–9.5 hours on the local host.

The frozen gem5 binary is a separate asset, with its SHA-256 in `MNIST_MANIFEST.json` and source identity and repair patch under `gem5/`. Its dynamic dependencies require an x86-64 Ubuntu 24.04-compatible environment. On an Ubuntu 22.04 host use a compatible container if available. Ubuntu 24.04 packages for this build are `python3 qemu-user-static libpython3.12t64 libtcmalloc-minimal4 libhdf5-103-1t64 libhdf5-cpp-103-1t64 libprotobuf32t64 libpng16-16t64 zlib1g`. The supplied `Dockerfile.mnist` installs that environment. from this Git checkout, set `GEM5_OPT` to the absolute path of the frozen executable and run:

```sh
docker build -f Dockerfile.mnist -t cham-mnist-gem5 .
docker run --rm --user "$(id -u):$(id -g)" --network none \
  -v "$PWD:/work" -v "/path/to/assets:/assets:ro" -v "$GEM5_OPT:/sim/gem5.opt:ro" -w /work cham-mnist-gem5 \
  python3 analysis/network_application/reproduce_mnist.py preflight --assets /assets \
  --layer 1 --output server-L1-preflight --gem5 /sim/gem5.opt
```

After preflight passes, use `measure` with a fresh output directory to run the same layer.

The three fixtures contain independently encrypted inputs from the same quantized MNIST sample. `mnist/inputs/` holds the checkpoint, scales, layer vectors, weights and integer targets. `prepare_mnist_layers.py` regenerates the model and text inputs with NumPy 2.5.1, one BLAS thread and the four official gzip files from `https://storage.googleapis.com/cvdf-datasets/mnist/`. Input archive checksums are embedded in the script.

The fixture generator is under `source/standalone/benchmark/coefficient_hmvp/`. Compile it together with `raw_qp_rescale.cpp` as C++17 with the SEAL 3.7.2 source and generated headers. Link the SEAL static library built with `SEAL_THROW_ON_TRANSPARENT_CIPHERTEXT=OFF` and pthread. Invoke the generator as `reference OUTPUT 4096 ROWS COLS layer=mnist/inputs/L1.txt`, selecting the appropriate layer file. The timing entry uses the supplied hash-checked fixtures and guest. This directory also includes the guest rebuild recipe.

The accepted 10×64 result was 24,402,648 online cycles. Its exported logs use a root placeholder and omit the simulator host name. The original and exported hashes are retained separately. The 64×784 and 64×64 fixtures passed functional verification. The [December release](RELEASE.md#results) contains the accepted results for all three layers and the four-way comparison. These measurements cover plaintext-weight HMVP on independently encrypted activations.

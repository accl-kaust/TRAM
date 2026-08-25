CGRA-Compiler
=======================

CGRA mapping flow including placement and routing, data synchronization, optimization, visualization, and configuration generation


## Getting Started

### Dependencies

#### CMake

#### C++-11


### Clone the repository

```sh
git clone https://github.com/yhqiu16/TRAM
cd TRAM/cgra-compiler
```

### Build

Using the script build.sh
```sh
./build.sh
```

### Run

Using the script run.sh
```sh
./run.sh
```

Change the benchmark file path as you needed.
The generated result files are in the same dirrectory as the benchmark.


## Grail backend

`TramDesign` uses the generated `cgra_adg.json` as its structural authority and
`operations.json` as its operation ABI. It exports the full GPE, GIB, IB, OB,
registered-track, delay-pipe, feedback, and top-level I/O data plane as
`cgra-fabric/1`:

```sh
./build/tram-grail fabric \
  ../cgra-mg/src/main/resources/cgra_adg.json \
  ../cgra-mg/src/main/resources/operations.json \
  tram-fabric.json
```

After Grail emits a matching `cgra-mapping/1` package, lower its stable
instance/template decisions through the ADG submodule configuration slices and
the native configuration packet packer:

```sh
./build/tram-grail lower \
  ../cgra-mg/src/main/resources/cgra_adg.json \
  ../cgra-mg/src/main/resources/operations.json \
  tram-mapping.json config.bit
```

The bridge accepts only the exact mapping schema, fingerprint, context
capacity, required stable DFG `node` owner, declared template IDs, and
decimal-string literal binds. Configuration addresses, bit slices, packed data,
controllers, and loading remain native TRAM concerns and are not exposed in the
fabric document.




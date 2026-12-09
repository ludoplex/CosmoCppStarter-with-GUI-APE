# quantviz

A single-file viewer for what an LLM's quantization actually is: which quant
types each layer is stored in, how much of the model sits at each bits-per-weight
value, the fixed 8-D codebooks that i-quants snap to, and the exact bits of one
block: where the scale, grid index and signs live.

It is one Actually Portable Executable (`quantviz.com`) built with cosmocc. The
same file runs on Linux and Windows, on x86-64 and aarch64. The GUI is
cosmo-sokol (sokol_app + sokol_gfx + Nuklear). The windowing and GL libraries
are opened at run time through `cosmo_dlopen`; nothing is linked against host
libraries.

## Inputs

```
quantviz [options] MODEL.gguf [MORE.gguf ...]
```

| option | meaning |
|---|---|
| `MODEL.gguf` | a GGUF file; a `-00001-of-0000N` name loads every shard present |
| `--at OFFSET` | the next GGUF starts OFFSET bytes into its file (a GGUF embedded in something else) |
| `--no-split` | do not expand split shards |
| `--raw FILE:OFFSET:TYPE[:N[:NAME]]` | headerless tensor data: N weights of ggml TYPE (name or id) at byte OFFSET (`0x..` allowed); N omitted = to end of file |
| `--tensor NAME --block N --group G` | initial selection |
| `--tab layers\|matrix\|tensors\|grid\|bits\|snap` | initial tab |
| `--filter TEXT` | only tensors whose name contains TEXT |
| `--tables` | count lookup tables (`token_embd`, Engram tables) in the statistics |
| `--size WxH` | window size (default 1600x1000) |
| `--dump` | print the report to stdout instead of opening a window |
| `--shot FILE.ppm` | open the window, render, save a PPM and exit |
| `--selftest` | check the decoders and bit layouts against fixed vectors |

Files may be truncated (for example header-only copies of a 250 GB split
model). Statistics come from the headers; the block views work on whatever
data is present, and the matrix marks tensors whose data is absent with a slash.

Environment: `QUANTVIZ_SCALE` (UI scale), `QUANTVIZ_SCALE_MUL` (initial value of
the snap tab's scale slider), `QUANTVIZ_DEBUG_INPUT=1` (log every mouse press and
release to stderr with the frame number, for chasing lost clicks).

## Views

- **Layers**: a parameter-weighted histogram of bits per weight on a log axis,
  with the mean, median and mode marked. Below, one row per layer: the upper bar
  is the share of parameters in each quant type, the lower bar the share of bytes.
  By default, lookup tables (token embeddings, Engram tables) are left out of
  the counts, because a 768M-row IQ4_NL table moves the "average" without
  touching any matmul. `--tables` or the checkbox puts them back.
- **Matrix**: tensor role × layer, coloured by type. Click a cell to select it.
- **Tensors**: the full list.
- **Grid**: the codebook of the chosen i-quant (IQ2_XXS 256 points, IQ2_XS 512,
  IQ2_S 1024, IQ1_S/M 2048, IQ4_NL 16 levels) projected on its two principal
  axes, coloured by how often the selected tensor uses each point. Next to it:
  the same vectors as parallel coordinates, and the permutation-class table.
  For each multiset of coordinate values it shows how many of its orderings the
  grid keeps; a class is "closed" when all of them are kept.
- **Bits**: every bit of one block, LSB first, coloured by field (super-scale,
  grid index, signs, sub-block scale, delta; for K-quants, super-min, packed
  6-bit scale/min pairs, low and high quant bits). The selected group's own bits are
  outlined white and its sub-block scale yellow. Hover over a bit for its
  meaning; click it to select its group. Below the grid, the decode is written
  out as a formula with the resulting weights.
- **Snap**: one group of 8 weights against the grid. It shows the weights
  divided by the scale, the nearest points with squared distances, the distance
  to the nearest Voronoi wall, and the sign-parity rule. The scale slider shows
  how far the scale must move before the group lands in another cell. For tensors
  that are not on a grid (Q5_K, Q8_0, F16…), pick a target codebook. The best
  scale is then searched for each 32-weight sub-block.

## Supported types

All ggml type ids are recognised, so the statistics and bpw values cover every
type. Block decode, bit layout and snap are implemented for IQ2_XXS, IQ2_XS,
IQ2_S, IQ1_S, IQ1_M, IQ4_NL, Q8_0, Q4_K, Q5_K and Q6_K. Decodes were checked
bit-exact (max |diff| 0) against llama.cpp's gguf-py `dequantize` on IQ1_M,
IQ2_XXS, IQ2_XS, IQ4_NL, Q5_K and Q6_K tensors.

## Build

Requires cosmocc (path via `COSMOCC` or the toolchain file), cmake and ninja.

```
cmake -S quantviz -B build/quantviz -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/quantviz/cmake/cosmocc.cmake
cmake --build build/quantviz
./build/quantviz/quantviz.com --selftest
```

The post-build step zips this README and the third-party licences into the
binary (readable at `/zip/` from inside it).

## Third party

- `third_party/cosmo-sokol`: see `README.cosmo` there (origin, local fix).
- `third_party/ggml-tables`: codebook and sign tables from llama.cpp (MIT),
  see `README.cosmo` there.

## Known limits

- Nuklear's draw list uses 16-bit indices, so one frame must stay under 65535
  vertices. Codebooks of 1024 points or more are drawn as squares instead of
  circles to stay inside that budget.
- The macOS backend in cosmo-sokol is a stub; the binary runs on Linux (X11 +
  GL) and Windows.

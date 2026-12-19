# LZMA SDK 26.06 (7z decoder)

The app unpacks the pinned `.7z` archives of its game runtime with these files. They are taken
unchanged from the LZMA SDK by Igor Pavlov; the app's own code that uses them is
`host/src/platform/Unpack.cpp`.

- Version: 26.06 (2026-11-06)
- Download page: https://www.7-zip.org/sdk.html
- Archive (the link on that page): https://github.com/ip7z/7zip/releases/download/26.06/lzma2606.7z
- SHA-256 of `lzma2606.7z`: `1d9da340870b12712e9068be178a4436fbad785486b62aed6e2aa88ea1e3bb65`

Only what 7z extraction needs is kept: from `C/` the archive reader (`7zArcIn`, `7zBuf`,
`7zStream`, `7zDec`), CRC-32 (`7zCrc`, `7zCrcOpt`), the LZMA and LZMA2 decoders (`LzmaDec`,
`Lzma2Dec`), the branch filters (`Bcj2`, `Bra`, `Bra86`, `Delta`), `CpuArch` and the headers they
include, plus `7zVersion.h`; and `DOC/lzma-sdk.txt`, the SDK's own description and licence. The
files keep their CRLF line endings (see `.gitattributes`).

## Licence

From `DOC/lzma-sdk.txt`:

> LZMA SDK is written and placed in the public domain by Igor Pavlov.
>
> Some code in LZMA SDK is based on public domain code from another developers:
>   1) PPMd var.H (2001): Dmitry Shkarin
>   2) SHA-256: Wei Dai (Crypto++ library)
>
> Anyone is free to copy, modify, publish, use, compile, sell, or distribute the
> original LZMA SDK code, either in source code form or as a compiled binary, for
> any purpose, commercial or non-commercial, and by any means.

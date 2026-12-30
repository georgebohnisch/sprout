# Sources and third-party notices

The guest is built with [Retro68](https://github.com/autc04/Retro68/tree/a4a389c41e90b1095a40ccf13f28678b6cfbba86) and its Multiversal interfaces. See the [Retro68 licensing notes](https://github.com/autc04/Retro68#license) and [GCC runtime exception](https://github.com/autc04/Retro68/blob/master/COPYING.RUNTIME). The emulator, OS, ROMs, development systems and disk images are separate from this project.

Reference material for the Mac APIs includes [Open Transport](https://dev.os9.ca/techpubs/mac/OpenTransport/OpenTransport-63d.html), the [Open Transport function reference](https://leopard-adc.pepas.com/documentation/Carbon/Reference/Open_Transport/Reference/reference.html), [Cursor Device Manager](https://www.ioi-xd.net/os9docs/CursorDevices_8h.html) and [Time Manager](https://www.ioi-xd.net/os9docs/Timer_8h.html).

## Native application and tests

Sprout uses [yyjson 0.11.1](https://github.com/ibireme/yyjson/tree/0.11.1) under the [MIT license](yyjson-LICENSE.txt). The build verifies the source archive before extraction. The SDKs under test are the [TypeScript client](https://github.com/modelcontextprotocol/typescript-sdk) and [Python client](https://github.com/modelcontextprotocol/python-sdk).

Sprout links unmodified [zlib 1.3.1 from the pinned Retro68 source tree](https://github.com/autc04/Retro68/tree/a4a389c41e90b1095a40ccf13f28678b6cfbba86/binutils/zlib), by Jean-loup Gailly and Mark Adler. See its [license](https://github.com/autc04/Retro68/blob/a4a389c41e90b1095a40ccf13f28678b6cfbba86/binutils/zlib/LICENSE). The app uses zlib for PNG output.

The HTTPS build uses [Mbed TLS 4.1.2](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-4.1.2) and its bundled TF-PSA-Crypto library. The package includes their license files.

[Jitterentropy 3.7.0](https://github.com/smuellerDD/jitterentropy-library/tree/e783cf1c450bce4d72f95c9f9c84546a6094976a) is copyright 2014–2026 Stephan Mueller and 2021–2026 Joshua E. Hill. The package includes its BSD license. The build adapts the PowerPC header for Classic Mac OS without POSIX scheduling.

Sprout uses the HTTP parser and request pump from [ClassicNet](https://github.com/yllan/ClassicNet/tree/aed0d5076f4eb024118f96b4fc8ff5652c5b83e5) by Yung-Luen Lan. Its Apache 2.0 license and NOTICE are included in Notices. Sprout supplies Open Transport and TLS. The updater includes [ISRG Root X1 and X2](https://letsencrypt.org/certificates/). The build verifies both DER files against the SHA-256 fingerprints in `tools/classic-build.sh`.

## Aura

The Open Transport client record in `guest/network.c` and `native/transport.c` follows the ABI layout in Aura's `src/platform/macos9/ot.h` by Nathan Ollerenshaw.

```text
MIT License

Copyright (c) 2026 Nathan Ollerenshaw

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Monocypher

Sprout links [Monocypher 4.0.3](https://monocypher.org/download/). The following notice accompanies the application.

```text
Copyright (c) 2017-2023, Loup Vaillant
Copyright (c) 2017-2019, Michael Savage
Copyright (c) 2017-2023, Fabio Scotoni
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the
   distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

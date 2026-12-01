# Third-party notices

## OpenXR SDK

The headset program is built with the OpenXR loader from the OpenXR SDK (https://github.com/KhronosGroup/OpenXR-SDK, release
1.1.63). Its licence is Apache-2.0 OR MIT; XIris VR uses Apache-2.0 (`licenses/OpenXR-Apache-2.0.txt`).

- Copyright (c) 2017-2026 The Khronos Group Inc.
- Copyright (c) 2017-2019 Valve Corporation
- Copyright (c) 2017-2019 LunarG, Inc.

The loader contains JsonCpp (`licenses/jsoncpp.txt`).

## DirectX Shader Compiler

The download includes Microsoft's DirectX Shader Compiler, `dxcompiler.dll` and `dxil.dll` (version 1.8.2502, 32-bit), which
XIris needs to draw for the headset. They are the Windows SDK's redistributable copies (`Redist\D3D\x86`, on the SDK's REDIST
list), passed on under the Windows SDK's licence terms for distributable code. Copyright (c) Microsoft Corporation.
`dxcompiler.dll` contains LLVM, under the University of Illinois/NCSA Open Source License; that licence and the SDK's other
notices are in `licenses/Windows-SDK-third-party-notices.rtf`.

## XIris

XIris VR contains XIris (the `xiris` folder) and its renderer. Its notices, with d3d8to9's, Vana Client's and NVIDIA's, are in `xiris/THIRD_PARTY_NOTICES.md`.

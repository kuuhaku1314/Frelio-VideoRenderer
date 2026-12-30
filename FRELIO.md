# Frelio Video Renderer

This branch maintains the x64 DirectShow renderer used by Frelio. It is based on [MPC Video Renderer](https://github.com/Aleksoid1978/VideoRenderer/tree/1e8c29292a839d50eda86cda89d62365359ba3f3). Keep the upstream notices and GPL license with the matching source.

- The renderer has its own COM identities, settings and registration. The original renderer can remain installed.
- Source/GpuInput.h and GpuUnpack.h handle D3D11 delivery and fallback. Source/GpuPulse.h provides feedback for the producer. The default timing and presentation options are in Source/SurfaceOptions.h.
- Keep Source/SurfaceAbi.h byte-identical to vapoursynth_filter/src/SurfaceAbi.h in Frelio-VapourSynth-Filter. For an incompatible change update SurfaceAbiVersion and the IInput IID in both projects, then update the Frelio bridge, script and lock. Keep ordinary sample delivery available.

Initialize the pinned submodules with `git submodule update --init --recursive`. Place the two worktrees beside Frelio and run `./tools/Build-DirectShow.ps1` from Frelio in PowerShell 7. Use `-Trace` only for an instrumented build. The build does not register filters.

For a release, retain the generated DirectShow source archive, licenses and build instructions alongside the binaries. To rebuild from that archive use its own Rebuild.ps1 instead of the Git worktree procedure.

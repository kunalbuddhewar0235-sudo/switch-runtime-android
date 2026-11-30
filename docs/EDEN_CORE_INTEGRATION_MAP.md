# Pinned Eden core integration map

Status: source-mapped; not yet integrated or device-validated.

Pinned upstream:
- Repository: https://github.com/eden-emulator/mirror
- Commit: `ef22d01ad266118edfd67c7e04a07e4f019023a8`
- Android project: `src/android`
- Android flavor: `mainline`
- Android ABI filter: `arm64-v8a`
- Android minSdk for mainline: 33
- Android targetSdk: 36
- Android NDK: `30.0.16248370`
- Android CMake: `3.31.6`
- Gradle wrapper: 8.13
- Android Gradle Plugin: 8.13.2

## Component ownership decision

| Concern | Pinned upstream location | Integration decision |
|---|---|---|
| Android frontend and JNI | `src/android/app`, including `src/main/jni` | Treat as a working reference and candidate host frontend. Do not wholesale merge until UI/lifecycle/JNI contracts and permissions are compared. |
| Emulator lifecycle | `src/core/core.h`, `src/core/core.cpp` | Upstream core owns initialize, load, run, pause, stop and shutdown semantics. Wrap behind this repository's narrow Android-facing adapter. |
| CPU scheduling and execution | `src/core/cpu_manager.*`, `src/core/arm`, plus pinned Dynarmic dependency | Reuse upstream CPU backend and scheduler. Do not route retail guest execution through the experimental Stage 5 trampoline. Confirm the exact selected execution mode and JIT behavior from source/build configuration before exposing performance toggles. |
| Horizon kernel, process and services | `src/core/hle`, `src/core` kernel/process/thread subsystems | Upstream is the sole owner of guest kernel objects, process memory, threads, SVC handling, HIPC/CMIF and service lifetimes. No parallel partial kernel in the app shell. |
| Loader and filesystem | `src/core/loader`, `src/core/file_sys` | Use upstream title/container loading and filesystem abstractions. Keep the current ELF/NSO/NRO code as isolated diagnostics/fixtures until coverage comparison is complete. |
| Maxwell GPU command processing | `src/video_core` | Reuse upstream Maxwell engines, GPU state, memory tracking and command processing. |
| Shader translation | `src/shader_recompiler` | Reuse the upstream Maxwell shader frontend and supported host shader backends. Do not invent a separate shader translation pipeline. |
| Vulkan renderer and presentation | `src/video_core/renderer_vulkan`, `src/video_core/host_shaders` | Reuse renderer, scheduler, pipeline cache and presentation implementation. Validate Vulkan surface and driver behavior on Adreno 810 before performance tuning. |
| Device-specific policy | This repository's Android shell and diagnostics | Keep only host-side capability reporting, memory accounting policy, settings, telemetry and device validation that do not change guest-visible behavior. |

## Integration boundary

The adapter must not expose Eden internal types in Kotlin/JNI. Use a small C++ facade with:
- explicit lifecycle state and structured error codes;
- content URI/file-descriptor handoff rather than hard-coded filesystem paths;
- start, pause, resume, stop and shutdown operations;
- capability and diagnostic snapshots;
- bounded guest memory policy passed as configuration, never as a physical RAM reservation;
- renderer surface attach/detach operations tied to Android lifecycle;
- callbacks marshalled to a controlled JNI boundary.

The facade is an ownership boundary, not a second emulator implementation. It must delegate all guest semantics to the upstream core.

## Safe integration sequence

1. **Build gate:** compile pinned upstream Mainline arm64 APK in isolation. Record exact build failure/fix and artifact metadata.
2. **Binary inspection:** verify APK package, minSdk, arm64 native libraries, native dependencies and signing. Do not distribute an upstream-derived binary without completing the file/dependency licence audit.
3. **API inspection:** read the pinned upstream public core API and Android JNI call sites. Identify the minimum stable operations and thread ownership.
4. **Adapter prototype:** implement a separate adapter target or branch. Do not alter production startup or delete the current diagnostics.
5. **Lifecycle smoke test:** initialize and shut down core; attach/detach surface; test cancellation, repeated start/stop, activity recreation and JNI exception safety.
6. **Homebrew loader test:** load legal test content through upstream loader, validate process creation, kernel services, CPU execution and rendering.
7. **Device profiling:** collect CPU/JIT, shader compile, Vulkan queue, memory, frame pacing, thermals and input latency on the target phone.
8. **Promotion gate:** only make upstream the production backend after repeatable device tests. Keep Stage 5 backend diagnostic-only or retire it after comparison.

## Known build-tool dependency

The pinned upstream host shader build runs `glslangValidator` at CMake configure/build time to compile GLSL host shaders into embedded SPIR-V headers. The CI host therefore needs the `glslang-tools` package (or a compatible Vulkan SDK installation) in addition to Android SDK/NDK/CMake. This is a host build dependency, not an Android runtime library.

## Non-claims

- A successful upstream APK build does not mean the existing app has been integrated with Eden.
- A successful APK build does not prove installation or Vulkan operation on Adreno 810.
- Snapdragon branding alone does not prove driver compatibility, frame rate or low latency.
- No game compatibility, 30 FPS target or commercial title support is claimed until measured on the target device.

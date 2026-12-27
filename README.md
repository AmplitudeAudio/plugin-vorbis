# plugin-vorbis

The official Amplitude Audio plugin that adds encoding/decoding of OGG/Vorbis files to your project.

Requires the [Amplitude Audio SDK](https://github.com/AmplitudeAudio/sdk) 1.0.0 or later.

## Install

Projects built with [xmake](https://xmake.io) can add the plugin as a package:

```lua
add_repositories("amplitude-audio https://github.com/AmplitudeAudio/repo-xmake.git")
add_requires("amplitudeaudiosdk", "amplitude-plugin-vorbis", { configs = { shared = true } })

target("game")
  add_packages("amplitudeaudiosdk", "amplitude-plugin-vorbis")
```

Remove `shared = true` to link the SDK and the plugin statically.

For other projects, build the plugin as shown below, or download it from the [releases](https://github.com/AmplitudeAudio/plugin-vorbis/releases).

## Build

You need xmake 3.0.4 or later and a C++20 compiler. The SDK and the other dependencies are downloaded and built by xmake.

```bash
xmake f -m release        # or: -m debug
xmake build
xmake test
xmake install -o /path/to/sdk
```

The last command installs the library in `lib/<arch>-<platform>/shared`, the same folder as the libraries of the SDK. Add `--static_plugin=y` to the first command to build a static library instead, installed in `lib/<arch>-<platform>/static`. Plugins are always static on iOS and Android.

## Use

Load the plugin after the memory manager is initialized, and before the engine is:

```cpp
// Release builds
Engine::LoadPlugin(AM_OS_STRING("AmplitudeCodecVorbis"));

// Debug builds
Engine::LoadPlugin(AM_OS_STRING("AmplitudeCodecVorbis_d"));
```

If the library is not next to your game, call `Engine::AddPluginSearchPath()` first.

When the plugin is linked statically, reference it once in a source file of your game, then register it:

```cpp
// At global scope
AM_STATIC_LINK_PLUGIN(VorbisCodec)

// Before the initialization of the engine
Engine::RegisterStaticPlugins();
```

The engine then plays the `.ogg` files of your project like any other sound. The channels of 5.1 and 7.1 files are put in the order of the engine.

## License

Licensed under the [Apache License 2.0](https://github.com/AmplitudeAudio/plugin-vorbis/blob/main/LICENSE).

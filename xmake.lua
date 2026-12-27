-- Copyright (c) 2025-present Sparky Studios. All rights reserved.
--
-- Licensed under the Apache License, Version 2.0 (the "License");
-- you may not use this file except in compliance with the License.
-- You may obtain a copy of the License at
--
--     http://www.apache.org/licenses/LICENSE-2.0
--
-- Unless required by applicable law or agreed to in writing, software
-- distributed under the License is distributed on an "AS IS" BASIS,
-- WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
-- See the License for the specific language governing permissions and
-- limitations under the License.

-- Project definition
set_project("VorbisCodec")
set_version("0.5.0")
set_license("Apache-2.0")
set_languages("c++20")
set_description("The official Amplitude plugin to encode and decode OGG/Vorbis audio files.")
set_xmakever("3.0.4")

add_repositories("amplitude-audio https://github.com/AmplitudeAudio/repo-xmake.git main")

add_rules("mode.debug", "mode.release", "mode.coverage")
add_rules("plugin.compile_commands.autoupdate")

-- Options
option("as_package")
  set_default(false)
  set_showmenu(true)
  set_description("Configure as a package. This is useful when using Amplitude from sources instead of SDK installation.")
option_end()

option("static_plugin")
  set_default(false)
  set_showmenu(true)
  set_description("Build a static library, to link the plugin into the game. This is always the case on iOS and Android.")
option_end()

local kind = (has_config("static_plugin") or is_plat("iphoneos", "android")) and "static" or "shared"

-- Same CRT as the SDK, which uses the release one even in debug builds.
if is_plat("windows") then
  set_runtimes("MD")
  add_requireconfs("*", { configs = { runtimes = "MD" } })
end

-- Dependencies
add_requires("amplitudeaudiosdk >= 1.0.0", { debug = is_mode("debug"), configs = { shared = kind == "shared" } })
add_requires("libvorbis")

target("VorbisCodec")
  set_kind(kind)
  set_default(true)
  set_basename("AmplitudeCodecVorbis")

  if is_mode("debug") then
    set_suffixname("_d")
  end

  if not has_config("as_package") then
    set_prefixdir("/", { libdir = "lib/$(arch)-$(plat)/" .. kind, bindir = "lib/$(arch)-$(plat)/" .. kind })
  end

  add_packages("amplitudeaudiosdk", "libvorbis")

  -- Include paths
  add_includedirs("$(projectdir)", { public = false })
  add_includedirs("$(projectdir)/src", { public = false })

  add_defines("AM_BUILDSYSTEM_BUILDING_PLUGIN", { public = false })

  if kind == "static" then
    add_defines("AM_BUILDSYSTEM_STATIC_PLUGIN", { public = false })
  end

  add_files("src/**.cpp")
  add_files("Plugin.cpp")

  -- By default, xmake also installs the library of the SDK this plugin was built with, over the one of the user.
  on_install(function(target)
    local shared_windows = target:is_shared() and target:is_plat("windows")
    local dir = shared_windows and target:bindir() or target:libdir()

    os.mkdir(dir)
    os.vcp(target:targetfile(), dir)
    os.trycp(target:symbolfile(), path.join(dir, path.filename(target:symbolfile())))

    if shared_windows then
      os.mkdir(target:libdir())
      os.trycp(target:artifactfile("implib"), target:libdir())
    end
  end)
target_end()

-- One target per test: tests of a same target would all be built to the same file
for _, name in ipairs({ "encode_decode", "streaming" }) do
  target("test_" .. name)
    set_kind("binary")
    set_default(false)
    add_packages("amplitudeaudiosdk", "libvorbis")
    add_includedirs("$(projectdir)", "$(projectdir)/src")
    add_files("src/**.cpp", "test/" .. name .. "/*.cpp")
    add_tests("default")
  target_end()
end

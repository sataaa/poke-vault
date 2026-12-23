#!/usr/bin/env python3
"""Generate the host's Visual Studio project from the OpenSiv3D template.

    gen_project.py <template_dir> <proj_dir>

<proj_dir> must already hold src/ (the host sources). Writes:
  PokeVault.vcxproj   template project, our sources, /utf-8, include paths
  App/Resource.rc     the engine resources the host needs (rc paths are relative to App/)
  App/icon.ico        the app's icon: the logo's cartridge with a vault dial (tools/logo/logo.py)
  pvcore.vcxproj      src/app and src/platform (and the LZMA SDK's 7z decoder, C files from
                      third_party/lzma-sdk/C) as one static library, compiled once for the
                      tests and the tools
  host_tests.vcxproj, pv-firewall.vcxproj, firewall-check.vcxproj, link-check.vcxproj
                      console programs on top of pvcore
  all.proj            builds the projects named in $(Projects) (joined by +) in parallel

Which file goes into which project is in sources.txt (sources.py); a source that is not listed there,
or listed and missing, stops this. A file is only written when its content changes, so MSBuild's up-to-date checks hold.
"""
import pathlib
import re
import struct
import sys

import sources  # sources.py, beside this file

PROJECT_GUID = "7E1D5A52-6C1B-4C1E-9B0F-5056B5A11E01"

# Sources that do not use Siv3D: no precompiled header, no forced <Siv3D.hpp>,
# so <windows.h> never meets the Siv3D names.
PLAIN_DIRS = ("platform", "app")

# The LZMA SDK's 7z decoder (C, compiled as C): staged beside src/ by steps.sh.
LZMA_INC = "$(ProjectDir)third_party\\lzma-sdk\\C"

# Where steps.sh puts the repository's folders in the project folder.
STAGED = (("host/", ""), ("tools/link-check/", "link-check/"), ("tools/firewall-check/", "firewall-check/"),
          ("third_party/", "third_party/"))


def staged(proj: pathlib.Path, listed, *kinds):
    """The files of these kinds as the projects name them (src\\app\\Json.cpp), folder by folder."""
    out = []
    for path in sorted((pathlib.PurePosixPath(p) for k in kinds for p in listed[k]), key=lambda p: p.parts):
        start, to = next((s, t) for s, t in STAGED if str(path).startswith(s))
        rel = to + str(path)[len(start):]
        if not (proj / rel).is_file():
            sys.exit(f"gen_project: {path} is not in the project folder as {rel}")
        out.append(rel.replace("/", "\\"))
    return out


def gen_vcxproj(template: pathlib.Path, proj: pathlib.Path, listed) -> str:
    text = template.read_text(encoding="utf-8-sig")
    text = text.replace("$guid1$", PROJECT_GUID).replace("$safeprojectname$", "PokeVault")
    # Drop every item group except the configuration list; ours is added below.
    def keep(m):
        return m.group(0) if 'Label="ProjectConfigurations"' in m.group(0) else ""
    text = re.sub(r"\s*<ItemGroup[^>]*>.*?</ItemGroup>", keep, text, flags=re.S)
    text = re.sub(r"\s*<PostBuildEvent>.*?</PostBuildEvent>", "", text, flags=re.S)
    text = text.replace(
        "<AdditionalOptions>/Zc:__cplusplus %(AdditionalOptions)</AdditionalOptions>",
        "<AdditionalOptions>/Zc:__cplusplus /utf-8 %(AdditionalOptions)</AdditionalOptions>\n"
        "      <AdditionalIncludeDirectories>$(ProjectDir)src;$(ProjectDir)protocol;"
        f"{LZMA_INC};"
        "%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>",
    )
    if text.count("/utf-8") != 2:
        sys.exit("gen_project: template layout changed (AdditionalOptions not found)")

    items = []
    for rel in staged(proj, listed, "portable", "windows", "ui"):
        if rel.split("\\")[1] in PLAIN_DIRS:
            items.append(
                f'    <ClCompile Include="{rel}">\n'
                "      <PrecompiledHeader>NotUsing</PrecompiledHeader>\n"
                "      <ForcedIncludeFiles></ForcedIncludeFiles>\n"
                "    </ClCompile>"
            )
        else:
            items.append(f'    <ClCompile Include="{rel}" />')
    for rel in staged(proj, listed, "vendored-c"):
        items.append(
            f'    <ClCompile Include="{rel}">\n'
            "      <PrecompiledHeader>NotUsing</PrecompiledHeader>\n"
            "      <ForcedIncludeFiles></ForcedIncludeFiles>\n"
            "    </ClCompile>"
        )
    items.append(
        '    <ClCompile Include="stdafx.cpp">\n'
        "      <PrecompiledHeader>Create</PrecompiledHeader>\n"
        "    </ClCompile>"
    )
    group = (
        "  <ItemGroup>\n" + "\n".join(items) + "\n  </ItemGroup>\n"
        '  <ItemGroup>\n    <ClInclude Include="stdafx.h" />\n  </ItemGroup>\n'
        '  <ItemGroup>\n    <ResourceCompile Include="App\\Resource.rc" />\n  </ItemGroup>\n'
    )
    marker = '  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.targets" />'
    if marker not in text:
        sys.exit("gen_project: template layout changed (Cpp.targets import not found)")
    return text.replace(marker, group + marker)


def write_if_changed(path: pathlib.Path, data) -> None:
    data = data.encode("utf-8") if isinstance(data, str) else data
    if path.exists() and path.read_bytes() == data:
        return
    path.write_bytes(data)


def guid_for(name: str) -> str:
    import uuid
    return str(uuid.uuid5(uuid.UUID(PROJECT_GUID), name)).upper()


def plain_vcxproj(name: str, kind: str, sources, includes=(), refs=()) -> str:
    """A console program or static library without Siv3D: /O2 /W3 /utf-8 /MP, C++20, static CRT.
    /bigobj: the unit tests are one file with more sections than an object file otherwise holds."""
    items = "\n".join(f'    <ClCompile Include="{s}" />' for s in sources)
    refs_xml = "\n".join(
        f'    <ProjectReference Include="{r}.vcxproj"><Project>{{{guid_for(r)}}}</Project></ProjectReference>'
        for r in refs)
    inc = ";".join(["$(ProjectDir)src", "$(ProjectDir)protocol", LZMA_INC, *[f"$(ProjectDir){i}" for i in includes]])
    return f"""<?xml version="1.0" encoding="utf-8"?>
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
    <ProjectConfiguration Include="Release|x64"><Configuration>Release</Configuration><Platform>x64</Platform></ProjectConfiguration>
  </ItemGroup>
  <PropertyGroup Label="Globals">
    <VCProjectVersion>17.0</VCProjectVersion>
    <ProjectGuid>{{{guid_for(name)}}}</ProjectGuid>
    <RootNamespace>{name.replace("-", "_")}</RootNamespace>
    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.Default.props" />
  <PropertyGroup Label="Configuration">
    <ConfigurationType>{kind}</ConfigurationType>
    <UseDebugLibraries>false</UseDebugLibraries>
    <PlatformToolset>v143</PlatformToolset>
    <CharacterSet>Unicode</CharacterSet>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.props" />
  <PropertyGroup>
    <OutDir>$(ProjectDir)out\\$(ProjectName)\\</OutDir>
    <IntDir>$(ProjectDir)obj\\$(ProjectName)\\</IntDir>
    <TargetName>$(ProjectName)</TargetName>
    <LinkIncremental>false</LinkIncremental>
  </PropertyGroup>
  <ItemDefinitionGroup>
    <ClCompile>
      <WarningLevel>Level3</WarningLevel>
      <Optimization>MaxSpeed</Optimization>
      <LanguageStandard>stdcpp20</LanguageStandard>
      <RuntimeLibrary>MultiThreaded</RuntimeLibrary>
      <MultiProcessorCompilation>true</MultiProcessorCompilation>
      <DebugInformationFormat>None</DebugInformationFormat>
      <SDLCheck>false</SDLCheck>
      <AdditionalOptions>/utf-8 /bigobj %(AdditionalOptions)</AdditionalOptions>
      <AdditionalIncludeDirectories>{inc};%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
    <Link>
      <SubSystem>Console</SubSystem>
      <GenerateDebugInformation>false</GenerateDebugInformation>
    </Link>
  </ItemDefinitionGroup>
  <ItemGroup>
{items}
  </ItemGroup>
  <ItemGroup>
{refs_xml}
  </ItemGroup>
  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.targets" />
</Project>
"""


def all_proj(names) -> str:
    """msbuild all.proj /m /p:Projects=PokeVault+host_tests : those projects, side by side."""
    items = "\n".join(
        f"    <ToBuild Include=\"{n}.vcxproj\" Condition=\"$([System.String]::Copy('+$(Projects)+').Contains('+{n}+'))\" />"
        for n in names)
    return f"""<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <!-- msbuild all.proj /m /p:Projects=PokeVault+host_tests : those projects, side by side. -->
  <ItemGroup>
{items}
  </ItemGroup>
  <Target Name="Build">
    <MSBuild Projects="@(ToBuild)" BuildInParallel="true" Properties="Configuration=Release;Platform=x64" />
  </Target>
</Project>
"""


def gen_plain_projects(proj: pathlib.Path, listed) -> None:
    core = staged(proj, listed, "portable", "windows") + staged(proj, listed, "vendored-c")
    write_if_changed(proj / "pvcore.vcxproj", plain_vcxproj("pvcore", "StaticLibrary", core))
    write_if_changed(proj / "host_tests.vcxproj",
                     plain_vcxproj("host_tests", "Application", staged(proj, listed, "tests"), refs=["pvcore"]))
    # The firewall helper: started by the app through Windows' permission prompt.
    write_if_changed(proj / "pv-firewall.vcxproj",
                     plain_vcxproj("pv-firewall", "Application", staged(proj, listed, "helper"), refs=["pvcore"]))
    # The by-hand firewall check; it plays the games with link-check's Gen 1 player.
    write_if_changed(proj / "firewall-check.vcxproj",
                     plain_vcxproj("firewall-check", "Application", staged(proj, listed, "firewall-check"),
                                   includes=["link-check"], refs=["pvcore"]))
    write_if_changed(proj / "link-check.vcxproj",
                     plain_vcxproj("link-check", "Application", staged(proj, listed, "link-check"),
                                   includes=["tests"], refs=["pvcore"]))
    names = ["PokeVault", "pvcore", "host_tests", "pv-firewall", "firewall-check", "link-check"]
    write_if_changed(proj / "all.proj", all_proj(names))


def gen_rc(template_rc: pathlib.Path) -> str:
    out = []
    for line in template_rc.read_text(encoding="utf-8-sig").splitlines():
        m = re.match(r"\s*Resource\((engine/[^)]+)\)", line)
        if m:
            path = m.group(1)
            # Keep shaders, box-shadow textures, the minimal font and one fallback face.
            if path.startswith("engine/font/") and path not in (
                "engine/font/min/siv3d-min.woff",
                "engine/font/mplus/mplus-1p-regular.ttf.zstdcmp",
            ):
                continue
            if path.startswith("engine/soundfont/"):
                continue
        out.append(line)
    return "\n".join(out) + "\n"


def icon_pixels(size: int):
    """RGBA rows (top to bottom) of the app's icon, from the logo's own shapes."""
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "logo"))
    import logo  # tools/logo/logo.py

    return logo.icon_rows(size)


def gen_ico() -> bytes:
    sizes = [16, 24, 32, 48, 64, 256]
    images = []
    for s in sizes:
        rows = icon_pixels(s)
        pixels = b"".join(bytes((b, g, r, a)) for row in reversed(rows) for (r, g, b, a) in row)
        mask_row = ((s + 31) // 32) * 4
        header = struct.pack("<IiiHHIIiiII", 40, s, s * 2, 1, 32, 0, len(pixels), 0, 0, 0, 0)
        images.append(header + pixels + bytes(mask_row * s))
    out = struct.pack("<HHH", 0, 1, len(sizes))
    offset = 6 + 16 * len(sizes)
    for s, img in zip(sizes, images):
        dim = 0 if s >= 256 else s
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(img), offset)
        offset += len(img)
    return out + b"".join(images)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    template, proj = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    listed = sources.load()
    write_if_changed(proj / "PokeVault.vcxproj", gen_vcxproj(template / "OpenSiv3D_0.6.16.vcxproj", proj, listed))
    (proj / "App").mkdir(exist_ok=True)
    write_if_changed(proj / "App" / "Resource.rc", gen_rc(template / "App" / "Resource.rc"))
    write_if_changed(proj / "App" / "icon.ico", gen_ico())
    gen_plain_projects(proj, listed)


if __name__ == "__main__":
    main()

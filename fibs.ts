// LLM maintained
import { Builder, Config, ConfigDesc, Configurer, Project, Target, util } from "jsr:@floooh/fibs@^1";

export function configure(c: Configurer) {
  c.addImportOptions({
    emscripten: { useMinimalShellFile: false, initialMemory: 256 * 1024 * 1024 },
  });
  // only the configs from addBackendConfigs() have this option, the others use the default backend of the platform
  c.addImportOptions((p) => {
    const backend = p.activeConfig().options.backend;
    return backend === undefined ? {} : { sokol: { backend } };
  });
  addBackendConfigs(c);
  c.addImport({
    name: "extras",
    url: "https://github.com/floooh/fibs-extras",
    files: [
      "emscripten.ts", "macos.ts", "windows.ts", "sokolshdc.ts", "stdoptions.ts", "vscode.ts",
    ],
  });
  c.addImport({
    name: "libs",
    url: "https://github.com/floooh/fibs-libs",
    files: ["sokol.ts"],
  });
  c.addImport({ name: "dcimgui", url: "https://github.com/floooh/dcimgui", files: ["fibs.ts"] });
  c.addJob({ name: "shader", help: () => {}, validate: () => ({ valid: true, hints: [] }), build: buildShaderJob });
  c.addJob({
    name: "embed",
    help: () => {},
    validate: () => ({ valid: true, hints: [] }),
    build: buildEmbedJob,
    run: runEmbedJob,
  });
}

// WebGPU in the browser, Vulkan on Windows and Linux
function addBackendConfigs(c: Configurer) {
  const emsdkDir = `${c.sdkDir()}/emsdk`;
  // same as the emsc-* configs in emscripten.ts of fibs-extras, which can't be extended from here
  const emsc: Omit<ConfigDesc, "name" | "buildMode"> = {
    platform: "emscripten",
    compiler: "clang",
    runner: "emscripten",
    toolchainFile: `${emsdkDir}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake`,
    cmakeVariables: { CMAKE_EXECUTABLE_SUFFIX: ".html" },
    options: { backend: "wgpu" },
    validate: () => {
      const valid = util.dirExists(emsdkDir);
      return { valid, hints: valid ? [] : ["Emscripten SDK not installed (run 'fibs emsdk install')"] };
    },
  };
  const win: Omit<ConfigDesc, "name" | "buildMode"> = {
    platform: "windows",
    compiler: "msvc",
    options: { backend: "vulkan" },
    validate: () => {
      const valid = Deno.env.get("VULKAN_SDK") !== undefined;
      return { valid, hints: valid ? [] : ["Vulkan SDK not found (VULKAN_SDK isn't set)"] };
    },
  };
  const linux: Omit<ConfigDesc, "name" | "buildMode"> = { platform: "linux", options: { backend: "vulkan" } };
  for (const buildMode of ["debug", "release"] as const) {
    c.addConfig({ ...emsc, buildMode, name: `emsc-wgpu-make-${buildMode}`, generator: "make" });
    c.addConfig({ ...emsc, buildMode, name: `emsc-wgpu-ninja-${buildMode}`, generator: "ninja" });
    c.addConfig({ ...emsc, buildMode, name: `emsc-wgpu-vscode-${buildMode}`, generator: "ninja", opener: "vscode" });
    c.addConfig({ ...win, buildMode, name: `win-vk-vstudio-${buildMode}`, opener: "vstudio" });
    c.addConfig({ ...win, buildMode, name: `win-vk-vscode-${buildMode}`, generator: "ninja", opener: "vscode" });
    c.addConfig({ ...linux, buildMode, name: `linux-vk-make-${buildMode}`, generator: "make" });
    c.addConfig({ ...linux, buildMode, name: `linux-vk-ninja-${buildMode}`, generator: "ninja" });
    c.addConfig({ ...linux, buildMode, name: `linux-vk-vscode-${buildMode}`, generator: "ninja", opener: "vscode" });
  }
}

// The sokolshdc job doesn't know about @include, this also recompiles a shader when an included file has changed.
type ShaderArgs = { src: string; outDir: string; includes: string[] };
function buildShaderJob(p: Project, c: Config, t: Target, args: unknown) {
  const { src, outDir, includes } = args as ShaderArgs;
  const job = p.jobs().find((j) => j.name === "sokolshdc")!.build(p, c, t, { src, outDir });
  return { ...job, inputs: [...job.inputs, ...includes.map((path) => `${t.dir}/${path}`)] };
}

// Like the embedfiles job from fibs-extras, but this can write its output into the build directory.
type EmbedArgs = { outDir: string; header: string; files: string[] };
function buildEmbedJob(p: Project, _c: Config, _t: Target, args: unknown) {
  const { outDir, header, files } = args as EmbedArgs;
  return {
    name: "embed",
    inputs: files.map((file) => `${p.dir()}/data/${file}`),
    outputs: [`${outDir}/${header}`],
    addOutputsToTargetSources: true,
    args: {},
  };
}

// runs at build time in a separate process
async function runEmbedJob(inputs: string[], outputs: string[]): Promise<void> {
  const lines = ["// machine generated, do not edit!", "#pragma once", "#include <stdint.h>"];
  for (const path of inputs) {
    const bytes = await Deno.readFile(path);
    const name = path.split("/").pop()!.replace(".", "_");
    lines.push(`static const uint8_t embed_${name}[${bytes.length}] = {`);
    for (let i = 0; i < bytes.length; i += 32) {
      lines.push(bytes.subarray(i, i + 32).join(",") + ",");
    }
    lines.push("};", "");
  }
  await Deno.writeTextFile(outputs[0], lines.join("\n"));
}

const HEIGHTMAP = { header: "height.h", files: ["height.bin", "outer.bin"] };

const WORLD_SOURCES = [
  "world/building.c", "world/crags.c", "world/ground.c", "world/heightmap.c", "world/house.c", "world/landcover.c",
  "world/paths.c", "world/scatter.c", "world/settlement.c", "world/streams.c", "world/world.c", "world/worldgen.c",
  "world/internal/basalt.c", "world/internal/builder.c", "world/internal/church.c", "world/internal/crossings.c",
  "world/internal/farms.c", "world/internal/hammer.c", "world/internal/layout.c", "world/internal/towns.c",
];

export function build(b: Builder) {
  // headers from other projects
  b.addTarget("ext", "interface", (t) => {
    t.setDir("ext");
    t.addIncludeDirectories(["."]);
  });
  addApp(b, "miriquidi", false);
  addApp(b, "miriquidi-ui", true);
  // development tool, see src/tools/mapdump.c
  if (!b.isEmscripten()) {
    b.addTarget("mapdump", "plain-exe", (t) => {
      const outDir = t.buildDir();
      t.setDir("src");
      t.addSources(["tools/mapdump.c", ...WORLD_SOURCES]);
      t.addDependencies(["ext"]);
      t.addJob({ job: "embed", args: { outDir, ...HEIGHTMAP } });
      t.addIncludeDirectories([".", outDir]);
    });
  }
}

// with or without the debug UI, see src/app/ui.h
function addApp(b: Builder, name: string, ui: boolean) {
  b.addTarget(name, "windowed-exe", (t) => {
    const outDir = t.buildDir();
    t.setDir("src");
    t.addSources([
      "app/args.c", "app/attract.c", "app/input.c", "app/labels.c", "app/loading.c", "app/logo.c", "app/main.c",
      "app/night.c", "app/player.c", "app/screenshot.c",
      "base/sokol.c",
      "buildings/buildings.c",
      "buildings/internal/bridge_mesh.c", "buildings/internal/building_mesh.c", "buildings/internal/gallows_mesh.c",
      "buildings/internal/garden_mesh.c", "buildings/internal/graveyard_mesh.c", "buildings/internal/house_mesh.c",
      "buildings/internal/monastery_mesh.c", "buildings/internal/parts.c", "buildings/internal/props.c",
      "collision/collision.c",
      "map/map.c",
      "map/internal/font.c", "map/internal/guide.c", "map/internal/map_data.c",
      "procgen/foliage.c", "procgen/materials.c", "procgen/mesh.c",
      "render/render.c",
      "render/internal/air.c", "render/internal/atmosphere.c", "render/internal/clouds.c",
      "render/internal/ephemeris.c", "render/internal/post.c", "render/internal/stars.c",
      "terrain/terrain.c",
      "terrain/internal/rocks.c", "terrain/internal/sunmap.c",
      "text/lang.c", "text/places.c",
      "vegetation/vegetation.c",
      "vegetation/internal/forest.c", "vegetation/internal/habitat.c", "vegetation/internal/impostors.c",
      "vegetation/internal/plants.c", "vegetation/internal/trees.c",
      "water/water.c",
      ...WORLD_SOURCES,
    ]);
    t.addDependencies(["ext", "sokol"]);
    if (ui) {
      t.addSources(["app/ui.c", "app/ui_map.c"]);
      t.addDependencies(["imgui"]);
      t.addCompileDefinitions({ MIRIQUIDI_UI: "1", SOKOL_TRACE_HOOKS: "1" });
    }
    t.addJob({ job: "embed", args: { outDir, ...HEIGHTMAP } });
    t.addJob({ job: "embed", args: { outDir, header: "stars_data.h", files: ["stars.bin"] } });
    const shaders = [
      "app/logo.glsl", "app/night.glsl",
      "map/internal/map.glsl",
      "render/internal/air.glsl", "render/internal/clouds.glsl", "render/internal/post.glsl",
      "render/internal/render.glsl", "render/internal/stars.glsl",
      "terrain/internal/rocks.glsl", "terrain/internal/terrain.glsl",
      "vegetation/internal/vegetation.glsl",
      "water/internal/water.glsl",
    ];
    const includes = ["render/common.glsl", "terrain/internal/rock.glsl"];
    for (const src of shaders) {
      t.addJob({ job: "shader", args: { src, includes, outDir } });
    }
    t.addIncludeDirectories([".", outDir]);
    if (b.isMsvc()) {
      // structure was padded due to alignment specifier: this is expected for the uniform block structs
      t.addCompileOptions(["/wd4324"]);
    }
    if (b.isEmscripten()) {
      t.addLinkOptions([
        `--shell-file=${b.projectDir()}/web/shell.html`,
        "-sENVIRONMENT=web",
        "-sINCOMING_MODULE_JS_API=canvas",
      ]);
      if (b.activeConfig().options.backend !== "wgpu") {
        t.addLinkOptions(["-sMIN_WEBGL_VERSION=2", "-sMAX_WEBGL_VERSION=2"]);
      }
    }
  });
}

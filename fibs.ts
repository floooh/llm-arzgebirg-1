// LLM maintained
import { Builder, Config, ConfigDesc, Configurer, log, proj, Project, Target, util } from "jsr:@floooh/fibs@^1";

export function configure(c: Configurer) {
  c.addImportOptions({
    emscripten: { useMinimalShellFile: false, initialMemory: 256 * 1024 * 1024 },
  });
  // only some configs from addBackendConfigs() have this option, the others use the default backend of the platform
  c.addImportOptions((p) => {
    const backend = p.activeConfig().options.backend;
    // never without sokol, because 'webpage build' has several configs, and the options of the last one would stay
    return { sokol: backend === undefined ? {} : { backend } };
  });
  addBackendConfigs(c);
  addCheckConfigs(c);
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
  c.addCommand({ name: "webpage", help: webpageHelp, run: runWebpage });
}

// Finds bugs in C code, for both versions: with ASan and UBSan at runtime, see build(), or with the static analyzer of
// clang, which checks each file when it's compiled. Only Xcode can do this without an additional script.
function addCheckConfigs(c: Configurer) {
  for (const compute of [true, false]) {
    const prefix = compute ? "macos" : "macos-basic";
    const macos: Omit<ConfigDesc, "name"> = { platform: "macos", compiler: "appleclang", buildMode: "debug" };
    c.addConfig({
      ...macos, name: `${prefix}-sanitize-ninja-debug`, generator: "ninja", options: { compute, sanitize: true },
    });
    c.addConfig({
      ...macos, name: `${prefix}-analyze-xcode-debug`, generator: "xcode", opener: "xcode", options: { compute },
      cmakeVariables: {
        CMAKE_XCODE_ATTRIBUTE_RUN_CLANG_STATIC_ANALYZER: "YES",
        CMAKE_XCODE_ATTRIBUTE_CLANG_STATIC_ANALYZER_MODE: "deep",
      },
    });
  }
}

// WebGPU in the browser, Vulkan on Windows and Linux, and Metal without compute
function addBackendConfigs(c: Configurer) {
  const emsdkDir = `${c.sdkDir()}/emsdk`;
  // same as the emsc-* configs in emscripten.ts of fibs-extras, which can't be extended from here
  const emsc: Omit<ConfigDesc, "name" | "buildMode"> = {
    platform: "emscripten",
    compiler: "clang",
    runner: "emscripten",
    toolchainFile: `${emsdkDir}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake`,
    cmakeVariables: { CMAKE_EXECUTABLE_SUFFIX: ".html" },
    options: { backend: "wgpu", compute: true },
    validate: () => {
      const valid = util.dirExists(emsdkDir);
      return { valid, hints: valid ? [] : ["Emscripten SDK not installed (run 'fibs emsdk install')"] };
    },
  };
  // draws like the WebGL2 version, without storage buffers and compute shaders
  const emscBasic = { ...emsc, options: { backend: "wgpu" } };
  const win: Omit<ConfigDesc, "name" | "buildMode"> = {
    platform: "windows",
    compiler: "msvc",
    options: { backend: "vulkan", compute: true },
    validate: () => {
      const valid = Deno.env.get("VULKAN_SDK") !== undefined;
      return { valid, hints: valid ? [] : ["Vulkan SDK not found (VULKAN_SDK isn't set)"] };
    },
  };
  const linux: Omit<ConfigDesc, "name" | "buildMode"> = {
    platform: "linux",
    options: { backend: "vulkan", compute: true },
  };
  // the other macos-* configs are built into fibs and fibs-extras, and have compute, see hasCompute()
  const macosBasic: Omit<ConfigDesc, "name" | "buildMode"> = {
    platform: "macos",
    compiler: "appleclang",
    options: { compute: false },
  };
  for (const buildMode of ["debug", "release"] as const) {
    c.addConfig({ ...emsc, buildMode, name: `emsc-wgpu-make-${buildMode}`, generator: "make" });
    c.addConfig({ ...emsc, buildMode, name: `emsc-wgpu-ninja-${buildMode}`, generator: "ninja" });
    c.addConfig({ ...emsc, buildMode, name: `emsc-wgpu-vscode-${buildMode}`, generator: "ninja", opener: "vscode" });
    c.addConfig({ ...emscBasic, buildMode, name: `emsc-wgpu-basic-make-${buildMode}`, generator: "make" });
    c.addConfig({ ...emscBasic, buildMode, name: `emsc-wgpu-basic-ninja-${buildMode}`, generator: "ninja" });
    c.addConfig({ ...win, buildMode, name: `win-vk-vstudio-${buildMode}`, opener: "vstudio" });
    c.addConfig({ ...win, buildMode, name: `win-vk-vscode-${buildMode}`, generator: "ninja", opener: "vscode" });
    c.addConfig({ ...macosBasic, buildMode, name: `macos-basic-make-${buildMode}`, generator: "make" });
    c.addConfig({ ...macosBasic, buildMode, name: `macos-basic-ninja-${buildMode}`, generator: "ninja" });
    c.addConfig({
      ...macosBasic, buildMode, name: `macos-basic-vscode-${buildMode}`, generator: "ninja", opener: "vscode",
    });
    c.addConfig({
      ...macosBasic, buildMode, name: `macos-basic-xcode-${buildMode}`, generator: "xcode", opener: "xcode",
    });
    c.addConfig({ ...linux, buildMode, name: `linux-vk-make-${buildMode}`, generator: "make" });
    c.addConfig({ ...linux, buildMode, name: `linux-vk-ninja-${buildMode}`, generator: "ninja" });
    c.addConfig({ ...linux, buildMode, name: `linux-vk-vscode-${buildMode}`, generator: "ninja", opener: "vscode" });
  }
}

// with storage buffers and compute shaders, see "Two versions" in docs/spec/rendering.md
function hasCompute(b: Builder): boolean {
  const compute = b.activeConfig().options.compute;
  // the built-in configs don't have this option, and can't be changed from here
  return compute === undefined ? b.isMacOS() : compute === true;
}

// directories of the web versions on the page, and the first part of the names of their configs
const WEB_VERSIONS = { "webgl2": "emsc", "webgpu": "emsc-wgpu", "webgpu-basic": "emsc-wgpu-basic" };

function webpageHelp() {
  log.helpCmd(["webpage build", "webpage serve"], "build the complete web page, or show it in the browser");
}

async function runWebpage(p: Project, args: string[]) {
  const dir = `${p.fibsDir()}/webpage`;
  if (args.length === 2 && args[1] === "build") {
    await buildWebpage(p, dir);
  } else if (args.length === 2 && args[1] === "serve") {
    if (!util.fileExists(`${dir}/index.html`)) {
      throw new Error("no web page found (run 'fibs webpage build' first)");
    }
    // the same server and options as 'fibs run' with an emsc-* config
    await util.runCmd("http-server", { args: ["-c-1", "-g", "-o"], cwd: dir });
  } else {
    throw new Error("expected 'build' or 'serve' (run 'fibs help webpage')");
  }
}

// also used by .github/workflows/deploy.yml
async function buildWebpage(p: Project, dir: string) {
  const activeConfig = p.activeConfig();
  const generator = await p.tool("ninja").exists() ? "ninja" : "make";
  const configs = Object.entries(WEB_VERSIONS).map(([version, name]) => {
    return { version, config: p.config(`${name}-${generator}-release`) };
  });
  try {
    for (const { config } of configs) {
      log.section(`building ${config.name}`);
      await proj.generate(config);
      await proj.build({});
    }
  } finally {
    // the CMake files in the project directory are only for one config
    await proj.generate(activeConfig);
  }
  // only now, so that the old page stays when something can't be built
  if (util.dirExists(dir)) {
    Deno.removeSync(dir, { recursive: true });
  }
  for (const { version, config } of configs) {
    util.ensureDir(`${dir}/${version}`);
    for (const name of ["miriquidi", "miriquidi-ui"]) {
      for (const ext of ["html", "js", "wasm"]) {
        Deno.copyFileSync(`${p.distDir(config.name)}/${name}.${ext}`, `${dir}/${version}/${name}.${ext}`);
      }
    }
  }
  const files = [
    "history.html", "making.html", "style.css", "lang.js", "zoom.js", "logo.svg", "favicon.svg", "postcard.jpg",
    "app.webmanifest",
  ];
  for (const file of files) {
    Deno.copyFileSync(`${p.dir()}/web/${file}`, `${dir}/${file}`);
  }
  // the pictures in history.html and making.html
  util.ensureDir(`${dir}/images`);
  for (const { name } of Deno.readDirSync(`${p.dir()}/docs/images`)) {
    if (/^(old|photo|page)-.*\.jpg$/.test(name)) {
      Deno.copyFileSync(`${p.dir()}/docs/images/${name}`, `${dir}/images/${name}`);
    }
  }
  const startPage = addUpdateTime(Deno.readTextFileSync(`${p.dir()}/web/index.html`));
  // the other two names are for old links
  for (const file of ["index.html", "miriquidi.html", "miriquidi-ui.html"]) {
    Deno.writeTextFileSync(`${dir}/${file}`, startPage);
  }
  log.info(`web page is in ${dir}`);
}

function addUpdateTime(html: string): string {
  const time = (locale: string) => {
    return new Date().toLocaleString(locale, { dateStyle: "long", timeStyle: "short", timeZone: "UTC" }) + " UTC";
  };
  const placeholder = '<span id="updated">';
  if (!html.includes(placeholder)) {
    throw new Error(`${placeholder} not found in web/index.html`);
  }
  const text = `<span lang="en">Updated ${time("en-GB")}</span><span lang="de">Stand: ${time("de-DE")}</span>`;
  return html.replace(placeholder, placeholder + text);
}

// The sokolshdc job doesn't know about @include, this also recompiles a shader when an included file has changed.
type ShaderArgs = { src: string; outDir: string; includes: string[]; compute: boolean };
function buildShaderJob(p: Project, c: Config, t: Target, args: unknown) {
  const { src, outDir, includes, compute } = args as ShaderArgs;
  const job = p.jobs().find((j) => j.name === "sokolshdc")!.build(p, c, t, {
    src,
    outDir,
    ...(compute ? { defines: ["COMPUTE"] } : {}),
  });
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

const PROCGEN_SOURCES = [
  "procgen/impl/bridge_mesh.c", "procgen/impl/building.c", "procgen/impl/building_mesh.c",
  "procgen/impl/building_parts.c", "procgen/impl/detail.c", "procgen/impl/foliage.c",
  "procgen/impl/gallows_mesh.c", "procgen/impl/garden_mesh.c", "procgen/impl/graveyard_mesh.c", "procgen/impl/house.c",
  "procgen/impl/house_mesh.c", "procgen/impl/materials.c", "procgen/impl/mesh.c", "procgen/impl/monastery_mesh.c",
  "procgen/impl/prop.c", "procgen/impl/rock.c", "procgen/impl/stone.c", "procgen/impl/tree.c",
];

const WORLD_SOURCES = [
  "world/impl/builder.c", "world/impl/church.c", "world/impl/crags.c", "world/impl/crossings.c", "world/impl/farms.c",
  "world/impl/ground.c", "world/impl/hammer.c", "world/impl/heightmap.c", "world/impl/landcover.c",
  "world/impl/layout.c", "world/impl/paths.c", "world/impl/scatter.c", "world/impl/settlement.c",
  "world/impl/streams.c", "world/impl/towns.c", "world/impl/world.c", "world/impl/worldgen.c",
];

// without the output, see src/sound/soundscape.h
const SOUNDSCAPE_SOURCES = [
  "sound/impl/animals.c", "sound/impl/brook.c", "sound/impl/calls.c", "sound/impl/echo.c", "sound/impl/hum.c",
  "sound/impl/soundscape.c", "sound/impl/space.c", "sound/impl/voice.c", "sound/impl/wind.c",
];

export function build(b: Builder) {
  if (b.activeConfig().options.sanitize) {
    // float-cast-overflow isn't a part of 'undefined'. Without optimization, creating the world takes too long.
    const sanitize = "-fsanitize=address,undefined,float-cast-overflow";
    b.addCompileOptions([sanitize, "-O1"]);
    b.addLinkOptions([sanitize]);
  }
  // headers from other projects
  b.addTarget("ext", "interface", (t) => {
    t.setDir("ext");
    t.addIncludeDirectories(["."]);
  });
  addApp(b, "miriquidi", false);
  addApp(b, "miriquidi-ui", true);
  if (!b.isEmscripten()) {
    addTool(b, "mapdump", []);
    addTool(b, "sounddump", SOUNDSCAPE_SOURCES);
  }
}

// Development tools, see the comments in tools/*.c. They create the world, but have no window.
function addTool(b: Builder, name: string, sources: string[]) {
  b.addTarget(name, "plain-exe", (t) => {
    const outDir = t.buildDir();
    const all = [...PROCGEN_SOURCES, ...WORLD_SOURCES, ...sources];
    t.addSources([`tools/${name}.c`, ...all.map((path) => `src/${path}`)]);
    t.addDependencies(["ext"]);
    t.addJob({ job: "embed", args: { outDir, ...HEIGHTMAP } });
    t.addIncludeDirectories(["src", outDir]);
  });
}

// with or without the debug UI, see src/hud/ui.h
function addApp(b: Builder, name: string, ui: boolean) {
  const isCompute = hasCompute(b);
  const versionSources = isCompute
    ? [
      "render/impl/blocks_compute.c", "render/impl/compute_buffers.c", "render/impl/meshes_compute.c",
      "render/impl/tiles_compute.c",
    ]
    : [
      "render/impl/blocks_webgl2.c", "render/impl/meshes_webgl2.c", "render/impl/tiles_webgl2.c",
    ];
  b.addTarget(name, "windowed-exe", (t) => {
    const outDir = t.buildDir();
    t.setDir("src");
    t.addSources([
      "main.c",
      "app/impl/args.c", "app/impl/screenshot.c",
      "base/impl/sokol.c",
      "buildings/impl/buildings.c", "buildings/impl/details.c", "buildings/impl/props.c",
      "collision/impl/collision.c",
      "gfx/impl/gfx_mesh.c", "gfx/impl/gfx_target.c", "gfx/impl/gfx_texture.c",
      "hud/impl/hud.c", "hud/impl/labels.c", "hud/impl/loading.c", "hud/impl/logo.c",
      "hud/impl/sticks.c",
      "map/impl/font.c", "map/impl/guide.c", "map/impl/map.c", "map/impl/map_data.c",
      "night/impl/night.c",
      "player/impl/attract.c", "player/impl/camera.c", "player/impl/input.c", "player/impl/player.c",
      "player/impl/travel.c",
      "render/impl/air.c", "render/impl/horizon.c", "render/impl/objects.c", "render/impl/post.c",
      "render/impl/render.c", ...versionSources,
      "sky/impl/atmosphere.c", "sky/impl/clouds.c", "sky/impl/ephemeris.c", "sky/impl/sky.c", "sky/impl/stars.c",
      "sky/impl/weather.c",
      "sound/impl/sound.c",
      "terrain/impl/rocks.c", "terrain/impl/sunmap.c", "terrain/impl/terrain.c",
      "text/impl/lang.c", "text/impl/places.c",
      "vegetation/impl/foliage_map.c", "vegetation/impl/forest.c", "vegetation/impl/habitat.c",
      "vegetation/impl/impostors.c", "vegetation/impl/plants.c", "vegetation/impl/variants.c",
      "vegetation/impl/vegetation.c",
      "water/impl/water.c",
      ...PROCGEN_SOURCES,
      ...WORLD_SOURCES,
      ...SOUNDSCAPE_SOURCES,
    ]);
    t.addDependencies(["ext", "sokol"]);
    if (ui) {
      t.addSources(["hud/impl/ui.c", "hud/impl/ui_culling.c", "hud/impl/ui_map.c", "render/impl/culling.c"]);
      t.addDependencies(["imgui"]);
      t.addCompileDefinitions({ MIRIQUIDI_UI: "1", SOKOL_TRACE_HOOKS: "1" });
    }
    t.addJob({ job: "embed", args: { outDir, ...HEIGHTMAP } });
    t.addJob({ job: "embed", args: { outDir, header: "stars_data.h", files: ["stars.bin"] } });
    const shaders = [
      "hud/impl/logo.glsl", "hud/impl/sticks.glsl",
      "map/impl/map.glsl",
      "night/impl/night.glsl",
      "render/impl/air.glsl", "render/impl/post.glsl", "render/impl/render.glsl",
      "sky/impl/background.glsl", "sky/impl/clouds.glsl", "sky/impl/stars.glsl",
      "terrain/impl/rocks.glsl", "terrain/impl/sunmap.glsl", "terrain/impl/terrain.glsl",
      "vegetation/impl/vegetation.glsl",
      "water/impl/water.glsl",
    ];
    const includes = ["render/common.glsl", "sky/sky.glsl", "terrain/impl/rock.glsl"];
    for (const src of shaders) {
      t.addJob({ job: "shader", args: { src, includes, outDir, compute: isCompute } });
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

// LLM maintained
import { Builder, Config, Configurer, Project, Target } from "jsr:@floooh/fibs@^1";

export function configure(c: Configurer) {
  c.addImportOptions({
    emscripten: { useMinimalShellFile: false, initialMemory: 256 * 1024 * 1024 },
  });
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
  c.addJob({ name: "shader", help: () => {}, validate: () => ({ valid: true, hints: [] }), build: buildShaderJob });
  c.addJob({
    name: "heightmap",
    help: () => {},
    validate: () => ({ valid: true, hints: [] }),
    build: buildHeightmapJob,
    run: runHeightmapJob,
  });
}

// The sokolshdc job doesn't know about @include, this also recompiles a shader when an included file has changed.
type ShaderArgs = { src: string; outDir: string; includes: string[] };
function buildShaderJob(p: Project, c: Config, t: Target, args: unknown) {
  const { src, outDir, includes } = args as ShaderArgs;
  const job = p.jobs().find((j) => j.name === "sokolshdc")!.build(p, c, t, { src, outDir });
  return { ...job, inputs: [...job.inputs, ...includes.map((path) => `${t.dir}/${path}`)] };
}

// Like the embedfiles job from fibs-extras, but this can write its output into the build directory.
function buildHeightmapJob(p: Project, _c: Config, _t: Target, args: unknown) {
  const { outDir } = args as { outDir: string };
  return {
    name: "heightmap",
    inputs: [`${p.dir()}/data/height.bin`],
    outputs: [`${outDir}/height.h`],
    addOutputsToTargetSources: true,
    args: {},
  };
}

// runs at build time in a separate process
async function runHeightmapJob(inputs: string[], outputs: string[]): Promise<void> {
  const bytes = await Deno.readFile(inputs[0]);
  const lines = ["// machine generated, do not edit!", "#pragma once", "#include <stdint.h>"];
  lines.push(`static const uint8_t embed_height_bin[${bytes.length}] = {`);
  for (let i = 0; i < bytes.length; i += 32) {
    lines.push(bytes.subarray(i, i + 32).join(",") + ",");
  }
  lines.push("};", "");
  await Deno.writeTextFile(outputs[0], lines.join("\n"));
}

const WORLD_SOURCES = [
  "world/ground.c", "world/heightmap.c", "world/landcover.c", "world/paths.c",
  "world/settlement.c", "world/streams.c", "world/worldgen.c",
];

export function build(b: Builder) {
  // headers from other projects
  b.addTarget("ext", "interface", (t) => {
    t.setDir("ext");
    t.addIncludeDirectories(["."]);
  });
  b.addTarget("miriquidi", "windowed-exe", (t) => {
    const outDir = t.buildDir();
    t.setDir("src");
    t.addSources([
      "app/main.c", "app/args.c", "app/input.c", "app/places.c", "app/player.c", "app/screenshot.c",
      "base/sokol.c",
      "buildings/building_mesh.c", "buildings/buildings.c", "buildings/collision.c",
      "procgen/foliage.c", "procgen/materials.c", "procgen/mesh.c",
      "render/render.c",
      "terrain/sunmap.c", "terrain/terrain.c",
      "vegetation/forest.c", "vegetation/impostors.c", "vegetation/plants.c", "vegetation/trees.c",
      "vegetation/vegetation.c",
      "water/water.c",
      ...WORLD_SOURCES,
    ]);
    t.addDependencies(["ext", "sokol"]);
    t.addJob({ job: "heightmap", args: { outDir } });
    const shaders = ["render/render.glsl", "terrain/terrain.glsl", "vegetation/vegetation.glsl", "water/water.glsl"];
    for (const src of shaders) {
      t.addJob({ job: "shader", args: { src, includes: ["render/common.glsl"], outDir } });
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
        "-sMIN_WEBGL_VERSION=2",
        "-sMAX_WEBGL_VERSION=2",
      ]);
      t.addCompileOptions(["-msimd128"]);
    }
  });
  // development tool, see src/tools/mapdump.c
  if (!b.isEmscripten()) {
    b.addTarget("mapdump", "plain-exe", (t) => {
      const outDir = t.buildDir();
      t.setDir("src");
      t.addSources(["tools/mapdump.c", ...WORLD_SOURCES]);
      t.addDependencies(["ext"]);
      t.addJob({ job: "heightmap", args: { outDir } });
      t.addIncludeDirectories([".", outDir]);
    });
  }
}

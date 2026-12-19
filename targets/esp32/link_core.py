import os

Import("env")

project_dir = env.subst("$PROJECT_DIR")
core_src = os.path.abspath(os.path.join(project_dir, "..", "..", "core", "src"))
build_dir = env.subst("$BUILD_DIR")

env.BuildSources(
    os.path.join(build_dir, "kinetic_core"),
    core_src,
    src_filter=["+<*.cpp>", "-<kinetic_c.cpp>"],
)

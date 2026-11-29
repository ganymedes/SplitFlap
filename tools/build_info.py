# PlatformIO pre-build script for the `rewrite` env.
#
# Gives src/v2/BuildInfo.cpp a new random build ID, the git version and the
# build time. Only that file gets the defines, so a build recompiles one file
# instead of everything (the old randomInt.py rewrote a header every build).

import datetime
import random
import subprocess

Import("env")  # noqa: F821 (provided by PlatformIO)

build_id = random.getrandbits(32) or 1

try:
    git = subprocess.check_output(
        ["git", "describe", "--always", "--dirty"],
        cwd=env["PROJECT_DIR"],  # noqa: F821
        stderr=subprocess.DEVNULL,
    ).decode().strip()
except Exception:
    git = "unknown"

build_time = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")


def add_build_info(env, node):
    if node.name != "BuildInfo.cpp":
        return node
    return env.Object(
        node,
        CPPDEFINES=list(env["CPPDEFINES"])
        + [
            ("SF_BUILD_ID", "%uu" % build_id),
            ("SF_GIT", env.StringifyMacro(git)),
            ("SF_BUILD_TIME", env.StringifyMacro(build_time)),
        ],
    )


env.AddBuildMiddleware(add_build_info)  # noqa: F821

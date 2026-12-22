#!/bin/sh
# Fetch the compiler, the hardware library and the uploader as git submodules under
# third_party/, each at the commit this program was built with.  The first run adds
# them (it needs "git init" to have been done); later runs check them out as committed.
set -eu
cd "$(dirname "$0")/.."

pin() {   # name, repository, branch, commit
	path="third_party/$1"
	if git ls-files --error-unmatch "$path" >/dev/null 2>&1; then
		git submodule update --init --depth 1 "$path"
		return
	fi
	git submodule add -b "$3" "$2" "$path"
	git -C "$path" checkout -q "$4"
	git config -f .gitmodules "submodule.$path.shallow" true
	git config -f .gitmodules "submodule.$path.ignore" dirty
	git add .gitmodules "$path"
}

pin oscar64 https://github.com/sdwfrost/oscar64.git f256k-support 9f73d351366b5b2001326e59cbfd3e8208d72d61
pin f256lib-oscar64 https://github.com/sdwfrost/f256lib-oscar64.git main 17429f491d6662a8b2bdbedcb9a412b011237e76
pin FoenixMgr https://github.com/FoenixRetro/FoenixMgr.git master 03197c46f9f80088c6948970c4e241cce8549a7b

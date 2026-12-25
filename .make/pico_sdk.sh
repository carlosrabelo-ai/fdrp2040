#!/usr/bin/env bash

# Resolve PICO_SDK_PATH from the environment or a project-local ignored clone.
resolve_pico_sdk_path() {
	local repo_root="$1"
	local path="${PICO_SDK_PATH:-}"

	if [[ -z "$path" ]]; then
		local candidate
		for candidate in "$repo_root/third_party/pico-sdk" "$repo_root/pico-sdk" "$repo_root/.pico-sdk"; do
			if [[ -f "$candidate/pico_sdk_init.cmake" ]]; then
				path="$candidate"
				break
			fi
		done
	fi

	if [[ -z "$path" ]]; then
		echo "error: PICO_SDK_PATH is not set and no local Pico SDK was found" >&2
		echo "hint:  run make setup to fetch local dependencies, or export PICO_SDK_PATH" >&2
		return 1
	fi

	if [[ ! -f "$path/pico_sdk_init.cmake" ]]; then
		echo "error: PICO_SDK_PATH does not look like a Pico SDK tree: $path" >&2
		return 1
	fi

	if [[ ! -d "$path/lib/mbedtls" ]]; then
		echo "error: Pico SDK at $path is missing lib/mbedtls" >&2
		echo "hint:  clone with submodules (--recurse-submodules) or use make setup" >&2
		return 1
	fi

	PICO_SDK_PATH="$(cd "$path" && pwd)"
	export PICO_SDK_PATH
	echo "Using Pico SDK: $PICO_SDK_PATH"
}

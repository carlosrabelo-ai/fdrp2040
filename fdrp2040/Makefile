MAKEFLAGS += --no-print-directory

.DEFAULT_GOAL := help

.PHONY: build check clean deb flash fmt help install lint package quality run setup test uninstall

help: ## Show available targets
	@echo "fdrp2040 - Available targets"
	@echo ""
	@grep -hE '^[a-zA-Z_-]+:.*## ' $(MAKEFILE_LIST) \
		| sort \
		| awk 'BEGIN {FS = ":.*## "} {printf "  %-15s %s\n", $$1, $$2}'

setup: ## Download dependencies
	@../.make/setup.sh

build: ## Build firmware (UF2/ELF) via Pico SDK
	@../.make/build.sh

run: ## Run flash helper (optional mount path)
	@../.make/run.sh

flash: ## Copy UF2 to UF2_MOUNT or print usage
	@../.make/flash.sh $(UF2_MOUNT)

test: ## Compile and run host tests
	@../.make/test.sh

install: ## Install flash helper + UF2 to ~/.local (requires prior make build)
	@../.make/install.sh

uninstall: ## Remove flash helper + UF2 from ~/.local
	@../.make/uninstall.sh

package: ## Build a .deb into dist/ (requires prior make build)
	@../.make/package.sh

deb: package ## Alias for package

check: ## Syntax-check host-portable sources
	@../.make/check.sh

lint: ## Run cppcheck when available
	@../.make/lint.sh

fmt: ## Format sources when clang-format is available
	@../.make/fmt.sh

quality: ## All quality checks
	@../.make/quality.sh

clean: ## Remove build artifacts
	@../.make/clean.sh

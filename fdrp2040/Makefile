MAKEFLAGS += --no-print-directory

.DEFAULT_GOAL := help

.PHONY: build check clean flash fmt help lint quality run setup test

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

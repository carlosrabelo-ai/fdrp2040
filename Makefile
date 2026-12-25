MAKEFLAGS += --no-print-directory

.DEFAULT_GOAL := help

.PHONY: build check clean flash fmt help lint quality run setup test

help: ## Show available targets
	@$(MAKE) -C fdrp2040 help

setup: ## Download dependencies (e.g. Catch2 header)
	@$(MAKE) -C fdrp2040 setup

build: ## Build firmware (UF2/ELF) via Pico SDK
	@$(MAKE) -C fdrp2040 build

run: ## Run flash helper (optional mount path)
	@$(MAKE) -C fdrp2040 run

flash: ## Copy UF2 to UF2_MOUNT or print usage
	@$(MAKE) -C fdrp2040 flash

test: ## Build and run host tests
	@$(MAKE) -C fdrp2040 test

check: ## Syntax-check host-portable sources
	@$(MAKE) -C fdrp2040 check

lint: ## Run cppcheck when available
	@$(MAKE) -C fdrp2040 lint

fmt: ## Format sources with clang-format when available
	@$(MAKE) -C fdrp2040 fmt

quality: ## Format, lint, test, and firmware build
	@$(MAKE) -C fdrp2040 quality

clean: ## Remove build artifacts
	@$(MAKE) -C fdrp2040 clean

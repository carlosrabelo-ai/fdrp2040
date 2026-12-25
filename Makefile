MAKEFLAGS += --no-print-directory

.DEFAULT_GOAL := help

.PHONY: build check clean deb flash fmt help install lint package quality run setup test uninstall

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

install: ## Install flash helper + UF2 to ~/.local (requires prior make build)
	@$(MAKE) -C fdrp2040 install

uninstall: ## Remove flash helper + UF2 from ~/.local
	@$(MAKE) -C fdrp2040 uninstall

package: ## Build a .deb into dist/ (requires prior make build)
	@$(MAKE) -C fdrp2040 package

deb: package ## Alias for package

clean: ## Remove build artifacts
	@$(MAKE) -C fdrp2040 clean

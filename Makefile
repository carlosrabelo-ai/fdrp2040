MAKEFLAGS += --no-print-directory

.DEFAULT_GOAL := help

.PHONY: help build clean

help: ## Show available targets
	@echo "fdrp2040 - Available targets"
	@echo ""
	@grep -hE '^[a-zA-Z_-]+:.*## ' $(MAKEFILE_LIST) \
		| sort \
		| awk 'BEGIN {FS = ":.*## "} {printf "  %-15s %s\n", $$1, $$2}'

build: ## Configure and build firmware (UF2/ELF)
	@./.make/build.sh

clean: ## Remove build artifacts
	@./.make/clean.sh

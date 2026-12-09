# Lint support: print the define sets without building; `make lint`.
# Part of the top-level Makefile; included, never run on its own.
# ---- LINT SUPPORT (2026-09-17) ----
# Print the EXACT -D sets a build compiles with, WITHOUT building.
# `make -n` is not usable for this (LESSONS "make -n REWRITES
# .build_flags"), and neither is this: the FLAGSTAMP `$(shell ...)` above
# runs at PARSE time on every invocation, so any make rewrites the stamp.
# tools/lint.sh saves and restores it around these targets.
.PHONY: print-defs line-defs candidate-defs lint lint-generic lint-32x diag
print-defs:
	@echo "MD $(MDCCFLAGS)"
	@echo "SH $(SHCCFLAGS)"
# the base list alone: not a configuration anything ships
line-defs:
	@$(MAKE) --no-print-directory GAME=$(GAME) $(LINE_FLAGS) print-defs
# THE SHIPPING SET: what `make candidate` compiles with
candidate-defs:
	@$(MAKE) --no-print-directory GAME=$(GAME) $(LINE_FLAGS) $(PORT_FLAGS) $(CANDIDATE_ALL) print-defs

# `make lint` = the whole health gate. See tools/lint.sh.
lint:
	@tools/lint.sh
lint-generic:
	@tools/lint.sh --generic
lint-32x:
	@tools/lint.sh --32x


# Every host diagnostic in tests/diagnostics (no emulator, no rom, no rig): pass / fail / known stale.
.PHONY: diag
diag:
	@python3 tests/diagnostics/run_all.py

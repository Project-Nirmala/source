GOALS = all iso run run-gui debug limine repo test test-toolchain disk-reset clean distclean
LIMINE = limine
ENVV = V="$(V)" SELFTEST="$(SELFTEST)" TRACE="$(TRACE)" NODISK="$(NODISK)" \
       HOSTCC="$(HOSTCC)" LIMINE="$(LIMINE)"

$(GOALS):
	@$(ENVV) sh scripts/dispatch.sh "$(MAKE)" $@

.DEFAULT:
	@$(ENVV) sh scripts/dispatch.sh "$(MAKE)" $@

.PHONY: $(GOALS)
.NOTPARALLEL:

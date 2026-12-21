GOALS = all iso run run-gui debug limine repo test disk-reset clean distclean
LIMINE = limine
ENVV = V="$(V)" SELFTEST="$(SELFTEST)" TRACE="$(TRACE)" NODISK="$(NODISK)" \
       HOSTCC="$(HOSTCC)" LIMINE="$(LIMINE)"

$(GOALS):
	@$(ENVV) sh scripts/build/dispatch.sh "$(MAKE)" $@

.DEFAULT:
	@$(ENVV) sh scripts/build/dispatch.sh "$(MAKE)" $@

.PHONY: $(GOALS)
.NOTPARALLEL:

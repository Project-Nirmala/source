GOALS = all iso run run-gui debug limine repo test disk-reset clean distclean
LIMINE = limine
ENVV = V="$(V)" SELFTEST="$(SELFTEST)" TRACE="$(TRACE)" NODISK="$(NODISK)" \
       HOSTCC="$(HOSTCC)" LIMINE="$(LIMINE)" MAKE_VERSION="$(MAKE_VERSION)"

$(GOALS):
	@$(ENVV) sh scripts/dispatch.sh "$(MAKE)" $@

.DEFAULT:
	@$(ENVV) sh scripts/dispatch.sh "$(MAKE)" $@

.PHONY: $(GOALS)

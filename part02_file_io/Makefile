# Part-level Makefile - recursively builds all sections
SECTIONS = $(sort $(wildcard */))

.PHONY: all clean $(SECTIONS)

all: $(SECTIONS)

$(SECTIONS):
	@echo "--- Building $@ ---"
	@$(MAKE) -C $@ || true

clean:
	@for dir in $(SECTIONS); do \
		$(MAKE) -C $$dir clean || true; \
	done

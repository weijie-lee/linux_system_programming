# Top-level Makefile for Linux System Programming knowledge base
# Recursively builds all parts

PARTS = $(sort $(wildcard part*/))

.PHONY: all clean $(PARTS)

all: $(PARTS)

$(PARTS):
	@echo "=== Building $@ ==="
	@$(MAKE) -C $@ || true

clean:
	@for dir in $(PARTS); do \
		echo "=== Cleaning $$dir ==="; \
		$(MAKE) -C $$dir clean || true; \
	done

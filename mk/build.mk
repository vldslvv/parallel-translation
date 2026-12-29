##@ Build

.PHONY: all
all: build ## Debug build (default)

.PHONY: build
build: .conan ## Build the debug binary
	$(CONAN_INSTALL) -s build_type=Debug
	cmake -B $(DEBUG_DIR) -DCMAKE_TOOLCHAIN_FILE=$(DEBUG_DIR)/generators/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug
	cmake --build $(DEBUG_DIR)

.PHONY: release
release: .conan ## Build the optimized release binary
	$(CONAN_INSTALL) -s build_type=Release
	cmake -B $(RELEASE_DIR) -DCMAKE_TOOLCHAIN_FILE=$(RELEASE_DIR)/generators/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Release
	cmake --build $(RELEASE_DIR)

INSTALL_MANIFEST := share/parallel-translation/install_manifest.txt

.PHONY: install
install: release ## Build release and install to PREFIX
	cmake --install "$(RELEASE_DIR)" --prefix "$(PREFIX)"
	install -Dm644 "$(RELEASE_DIR)/install_manifest.txt" "$(DESTDIR)$(PREFIX)/$(INSTALL_MANIFEST)"

.PHONY: uninstall
uninstall: ## Remove the installation under PREFIX
	sh tools/uninstall.sh "$(PREFIX)" "$(INSTALL_MANIFEST)"

.PHONY: clean
clean: ## Remove build outputs, keeping CMake configuration and Conan packages
	@set -e; for dir in "$(DEBUG_DIR)" "$(RELEASE_DIR)" "$(BUILD_DIR)"/profile*/cmake; do \
		if test -f "$$dir/CMakeCache.txt"; then cmake --build "$$dir" --target clean; fi; \
	done

.PHONY: distclean
distclean: ## Remove the entire build directory, including the local Conan cache
	rm -rf -- "$(BUILD_DIR)"

##@ Run And Test

.PHONY: run
run: release ## Build and run the release binary
	./$(RELEASE_DIR)/parallel-translation $(ARGS)

.PHONY: run-debug
run-debug: build ## Build and run the debug binary
	./$(DEBUG_DIR)/parallel-translation $(ARGS)

.PHONY: test
test: build ## Build and run tests
	ctest --test-dir $(DEBUG_DIR) --output-on-failure

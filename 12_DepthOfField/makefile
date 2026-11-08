CXX ?= g++
UNAME := $(shell uname)
OUTDIR := build
UTILS := ../Utils
CPPFLAGS := -I. -I$(UTILS)
CXXFLAGS := -std=c++20 -Wall -Wextra
ifeq ($(UNAME),Darwin)
  HOMEBREW_PREFIX ?= $(shell brew --prefix 2>/dev/null || echo /opt/homebrew)
  CPPFLAGS += -I$(HOMEBREW_PREFIX)/include
  LDLIBS := -L$(HOMEBREW_PREFIX)/lib -lglfw -lGLEW -framework OpenGL
else
  LDLIBS := -lglfw -lGLEW -lGL
endif

EMCC ?= em++
EM_FLAGS := -O2
WEB_CPPFLAGS := $(if $(wildcard Reference/DepthOfField.h),-DSOLUTION)
EM_UTILS_LIB := $(UTILS)/libutils_emscripten.a
NATIVE_RELEASE_LIB := $(OUTDIR)/release/libutils.a
EM_RELEASE_LIB := $(OUTDIR)/web_release/libutils.a
EMSDK_ENV ?= $(HOME)/emsdk/emsdk_env.sh
EMSDK_ACTIVATE = if command -v $(EMCC) >/dev/null 2>&1; then :; elif [ -f "$(EMSDK_ENV)" ]; then EMSDK_QUIET=1; export EMSDK_QUIET; . "$(EMSDK_ENV)" >/dev/null 2>&1; else echo "Emscripten not found"; exit 1; fi

.PHONY: all release solution solution_release clean emscripten emscripten_release emscripten_starter_release web-install utils_release utils_emscripten utils_emscripten_release
all: $(OUTDIR)/depth_of_field
release: $(OUTDIR)/release/depth_of_field
solution: $(OUTDIR)/depth_of_field_solution
solution_release: $(OUTDIR)/release/depth_of_field_solution
$(UTILS)/libutils.a:
	$(MAKE) -C $(UTILS)

$(OUTDIR)/depth_of_field: main.cpp Lighting.h GBufferShaders.h DepthOfField.h $(UTILS)/libutils.a
	@mkdir -p $(OUTDIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) main.cpp $(UTILS)/libutils.a $(LDLIBS) -o $@

$(OUTDIR)/depth_of_field_solution: main.cpp Lighting.h GBufferShaders.h Reference/DepthOfField.h $(UTILS)/libutils.a
	@mkdir -p $(OUTDIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DSOLUTION main.cpp $(UTILS)/libutils.a $(LDLIBS) -o $@

# Separate release artifacts prevent reusing debug objects when changing modes.
utils_release:
	$(MAKE) -C $(UTILS) release TARGET_NATIVE="../12_DepthOfField/$(NATIVE_RELEASE_LIB)" OBJDIR_NATIVE="../12_DepthOfField/$(OUTDIR)/release/utils"

$(OUTDIR)/release/depth_of_field: main.cpp Lighting.h GBufferShaders.h DepthOfField.h utils_release
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -O3 -DNDEBUG main.cpp $(NATIVE_RELEASE_LIB) $(LDLIBS) -o $@

$(OUTDIR)/release/depth_of_field_solution: main.cpp Lighting.h GBufferShaders.h Reference/DepthOfField.h utils_release
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -O3 -DNDEBUG -DSOLUTION main.cpp $(NATIVE_RELEASE_LIB) $(LDLIBS) -o $@

utils_emscripten:
	@$(EMSDK_ACTIVATE); $(MAKE) -C $(UTILS) emscripten

utils_emscripten_release:
	@$(EMSDK_ACTIVATE); $(MAKE) -C $(UTILS) emscripten_release TARGET_EM="../12_DepthOfField/$(EM_RELEASE_LIB)" OBJDIR_EM="../12_DepthOfField/$(OUTDIR)/web_release/utils"

# Use the local reference for the demo when available, otherwise build the exercise.
emscripten: utils_emscripten
emscripten_release: EM_FLAGS = -O3 -DNDEBUG
emscripten_release: EM_UTILS_LIB = $(EM_RELEASE_LIB)
emscripten_release: utils_emscripten_release
emscripten emscripten_release:
	@mkdir -p web
	@$(EMSDK_ACTIVATE); $(EMCC) -I. -I$(UTILS) -std=c++20 $(WEB_CPPFLAGS) main.cpp $(EM_UTILS_LIB) $(EM_FLAGS) -s ALLOW_MEMORY_GROWTH=1 -s USE_WEBGL2=1 -s MIN_WEBGL_VERSION=2 -s MAX_WEBGL_VERSION=2 -s USE_GLFW=3 -s FULL_ES3=1 -o web/solution.js

web-install: emscripten_release
	@mkdir -p html
	cp web/solution.js web/solution.wasm html/

emscripten_starter_release: utils_emscripten_release
	@mkdir -p web
	@$(EMSDK_ACTIVATE); $(EMCC) -I. -I$(UTILS) -std=c++20 main.cpp $(EM_RELEASE_LIB) -O3 -DNDEBUG -s ALLOW_MEMORY_GROWTH=1 -s USE_WEBGL2=1 -s MIN_WEBGL_VERSION=2 -s MAX_WEBGL_VERSION=2 -s USE_GLFW=3 -s FULL_ES3=1 -o web/starter.js

clean:
	rm -rf $(OUTDIR) web

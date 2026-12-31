COMMA := ,
# make GAME=mm7        -> out/mm7/mm7game.elf
# make GAME=mm6-mm8    -> out/mm6-mm8/mm7game.elf, one program for both games
GAME ?= mm7
ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)
OE := $(ROOT)/$(GAME)
TC ?= $(ROOT)/toolchain
T ?= $(ROOT)/openenroth/thirdparty
CXX := arm-none-eabi-g++
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
D := $(TC)/src/libdeflate
INC := -isystem $(TC)/src/stb -isystem $(D) -I$(OE)/src -I$(OE)/port/src -isystem $(TC)/src/minimp3 -I$(OE)/port/include -Iobj/gen -isystem $(T)/fmt/include -isystem $(T)/spdlog/include -isystem $(T)/glm -isystem $(T)/magic_enum/include -isystem $(T)/magic_enum/include/magic_enum -isystem $(T)/sol2/include -isystem $(T)/nlohmann_json/include -isystem $(T)/small_vector/source/include -isystem $(T)/fast_float/include -isystem $(T)/generator/include -isystem $(T)/lambda2/include -isystem $(T)/inifile_cpp/include -isystem $(T)/mio/include -isystem $(T)/cli11/include -isystem $(T)/tcpp/source -isystem $(T)/subprocess -isystem $(T)/ztd_text/include -isystem $(T)/luajit/src -isystem $(T)/imgui -isystem $(TC)/src/zlib -isystem $(TC)/src/libpng -isystem $(DEVKITPRO)/libctru/include -isystem $(TC)/src/FFmpeg
DEF := -D__3DS__ -DFMT_USE_NONTYPE_TEMPLATE_ARGS -DSOL_EXCEPTIONS_ALWAYS_UNSAFE=1 -DSOL_ALL_SAFETIES_ON=1 -DSOL_LUAJIT=1 -DSPDLOG_NO_TZ_OFFSET -DSPDLOG_NO_THREAD_ID -DSPDLOG_NO_TLS -DSPDLOG_FMT_EXTERNAL -DSPDLOG_COMPILED_LIB -DSPDLOG_DISABLE_DEFAULT_LOGGER -DNDEBUG -D_GNU_SOURCE -DOE_BUILD_COMPILER='"gcc16"' -DPROJECT_VERSION='"3ds-test"' -DOE_BUILD_PLATFORM='"3ds"' -DOE_BUILD_ARCHITECTURE='"armv6k"' -DMM_GIT_REVISION='"old3ds"' -DMM_BUILD_TIME='"2026-12-27"'
CXXFLAGS := -std=gnu++23 -O2 -fno-math-errno -fno-trapping-math -w -fmax-errors=0 -mword-relocations -ffunction-sections -fdata-sections $(ARCH) $(INC) $(DEF)
SRC := $(shell cd $(OE)/src && find . -name '*.cpp' | sed 's|^\./||' | grep -vE '/Tests/|_ut\.cpp|^Bin/|Platform/(Sdl|Main)|Renderer/OpenGL|OpenGL(Sample|Audio|Sound|Track)|RendererFactory|ImGui|Imgui|StackTraceOnCrash|^Scripting/|GUI/Overlay/|FFmpeg|OpenAL|Media/AudioB|MediaPlayer|EmbeddedFileSystem|String/Encoding|System/Process|Environment/(Win|Android)')
OBJ := $(SRC:%.cpp=obj/%.o)
PORT := $(patsubst $(OE)/port/src/%.cpp,obj/port/%.o,$(wildcard $(OE)/port/src/*.cpp))
Z := $(TC)/src/zlib
P := $(TC)/src/libpng
CDEP := $(patsubst %,obj/deflate/%.o,deflate_decompress zlib_decompress adler32 utils) $(patsubst $(Z)/%.c,obj/zlib/%.o,$(filter-out $(Z)/gz%,$(wildcard $(Z)/*.c))) $(patsubst %,obj/png/%.o,png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans pngwio pngwrite pngwtran pngwutil)
CXXDEP := obj/fmt/format.o obj/fmt/os.o $(patsubst $(T)/spdlog/src/%.cpp,obj/spdlog/%.o,$(filter-out %bundled_fmtlib_format.cpp,$(wildcard $(T)/spdlog/src/*.cpp)))
CF := -O2 -w -mword-relocations -ffunction-sections -fdata-sections $(ARCH) -I$(Z) -I$(P)
all: $(OBJ) $(PORT) $(CDEP) $(CXXDEP)
obj/port/%.o: $(OE)/port/src/%.cpp
	@mkdir -p obj/port log/port; $(CXX) $(CXXFLAGS) -MMD -c $< -o $@ 2> log/port/$*.log && echo "OK port/$*" || { echo "FAIL port/$*"; false; }
obj/zlib/%.o: $(Z)/%.c
	@mkdir -p obj/zlib; arm-none-eabi-gcc $(CF) -c $< -o $@
obj/deflate/%.o: $(D)/lib/%.c
	@mkdir -p obj/deflate; arm-none-eabi-gcc $(CF) -O3 -I$(D) -c $< -o $@
obj/png/%.o: $(P)/%.c
	@mkdir -p obj/png; arm-none-eabi-gcc $(CF) -c $< -o $@
obj/fmt/%.o: $(T)/fmt/src/%.cc
	@mkdir -p obj/fmt; $(CXX) $(CXXFLAGS) -c $< -o $@
obj/spdlog/%.o: $(T)/spdlog/src/%.cpp
	@mkdir -p obj/spdlog; $(CXX) $(CXXFLAGS) -c $< -o $@
obj/%.o: $(OE)/src/%.cpp
	@mkdir -p $(dir $@) log/$(dir $*)
	@if $(CXX) $(CXXFLAGS) -MMD -c $< -o $@ 2> log/$*.log; then echo "OK $*"; else echo "FAIL $*"; false; fi
obj/gen/%_shbin.h: $(OE)/port/src/%.v.pica
	@mkdir -p obj/gen; picasso -o obj/gen/$*.shbin $<
	@cd obj/gen && bin2s -a 4 -H $*_shbin.h $*.shbin > $*_shbin.s && arm-none-eabi-gcc $(ARCH) -c $*_shbin.s -o $*_shbin.o
obj/gen/default_font_bin.h:
	@mkdir -p obj/gen; cp $(TC)/libctru/libctru/data/default_font.bin obj/gen/
	@cd obj/gen && bin2s -a 4 -H default_font_bin.h default_font.bin > default_font_bin.s && arm-none-eabi-gcc $(ARCH) -c default_font_bin.s -o default_font_bin.o
GEN := $(patsubst $(OE)/port/src/%.v.pica,obj/gen/%_shbin.h,$(wildcard $(OE)/port/src/*.v.pica)) obj/gen/default_font_bin.h
$(PORT): | $(GEN)
obj/app/%.o: $(OE)/port/app/%.cpp | $(GEN)
	@mkdir -p obj/app log/app; $(CXX) $(CXXFLAGS) -MMD -c $< -o $@ 2> log/app/$*.log && echo "OK app/$*" || { echo "FAIL app/$*"; false; }
.PRECIOUS: obj/app/%.o mm7%.elf
mm7%.elf: obj/app/%.o $(OBJ) $(PORT) $(CDEP) $(CXXDEP)
	$(CXX) -specs=3dsx.specs -g $(ARCH) -Wl,--gc-sections,$(if $(filter mm6-mm8,$(GAME)),--wrap=__cxa_throw$(COMMA))--wrap=malloc,--wrap=free,--wrap=calloc,--wrap=realloc,--wrap=linearAlloc,--wrap=linearMemAlign,--wrap=linearFree,--wrap=FSFILE_Read,--wrap=FSUSER_OpenFile,--wrap=FSFILE_Write,--wrap=FSFILE_SetSize,--wrap=FSFILE_GetSize,--wrap=FSFILE_Close -Wl,-Map,mm7$*.map $^ $(GEN:.h=.o) -L$(DEVKITPRO)/libctru/lib -L$(TC)/src/FF2/libavformat -L$(TC)/src/FF2/libavcodec -L$(TC)/src/FF2/libavutil -lavformat -lavcodec -lavutil -lcitro3d -lctru -lm -o $@
-include $(OBJ:.o=.d) $(PORT:.o=.d) $(wildcard obj/app/*.d)

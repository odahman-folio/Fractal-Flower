NVCC   ?= nvcc
# RTX 50-series (Blackwell) is sm_120 and needs CUDA 12.8+.
# 40-series = 89, 30-series = 86, 20-series = 75, 16/GTX 1650 = 75, 10-series = 61.
ARCH   ?= 120
FLAGS   = -O3 -std=c++14 --use_fast_math -lineinfo \
          -gencode arch=compute_$(ARCH),code=sm_$(ARCH)
SRC     = src/main.cu src/render.cu
HDRS    = src/flower.cuh src/config.hpp src/png.hpp src/render.h \
          src/gui.hpp src/font6x8.hpp src/preview.hpp
BIN     = flower

# GLFW for the interactive window. Linux: apt install libglfw3-dev
GLFW_LIBS ?= -lglfw -lGL

all: $(BIN)

$(BIN): $(SRC) $(HDRS)
	$(NVCC) $(FLAGS) $(SRC) -o $(BIN)

preview: $(SRC) $(HDRS)
	$(NVCC) $(FLAGS) -DWITH_GLFW $(SRC) -o $(BIN) $(GLFW_LIBS)

# Fat binary covering Blackwell / Ada / Ampere / Turing.
portable: $(SRC)
	$(NVCC) -O3 -std=c++14 --use_fast_math \
	  -gencode arch=compute_75,code=sm_75 \
	  -gencode arch=compute_86,code=sm_86 \
	  -gencode arch=compute_89,code=sm_89 \
	  -gencode arch=compute_120,code=sm_120 \
	  $(SRC) -o $(BIN)

clean:
	rm -f $(BIN) $(BIN).exe *.exp *.lib

.PHONY: all preview portable clean

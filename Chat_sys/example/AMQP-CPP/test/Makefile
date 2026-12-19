LDLIBS += -lamqpcpp -lev -lgflags -lspdlog -lfmt -lpthread -ldl

all: public consume

public consume: %: %.cpp ../../common/Rabbitmq.hpp ../../common/Logger.hpp Makefile
	$(CXX) -std=c++17 $< -o $@ $(LDLIBS)

clean:
	rm -rf public consume

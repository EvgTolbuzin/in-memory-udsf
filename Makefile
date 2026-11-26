CXX = g++
CXXFLAGS = -std=c++20 -Wall -Wextra -O2 -I third_party -I include
LDFLAGS = -lpthread

TARGET = server
SRCS = src/main.cpp src/UdsfServer.cpp
OBJS = $(SRCS:.cpp=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean

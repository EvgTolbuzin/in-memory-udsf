#pragma once

#include "Database.h"
#include "httplib.h"

class UdsfServer {
public:
    void run();

private:
    httplib::Server server;
    Database database;
};

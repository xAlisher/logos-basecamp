cmake_minimum_required(VERSION 3.14)
project(RlnNotifyStubPlugin LANGUAGES CXX)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT.")
endif()

logos_module(
    NAME rln_notify_stub
    SOURCES
        src/rln_notify_stub_impl.h
        src/rln_notify_stub_impl.cpp
)

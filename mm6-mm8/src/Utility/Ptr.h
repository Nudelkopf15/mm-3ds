#pragma once
/** This variant of the engine passes raw pointers where newer versions have a pointer class. */
template<class T> using Ptr = T *;

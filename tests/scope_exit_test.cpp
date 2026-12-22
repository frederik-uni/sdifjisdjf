#include "../src/ScopeExit.h"
#include <cassert>
#include <stdexcept>
int main(){
 int calls=0;
 {phonevr::ScopeExit g([&]() noexcept {++calls;});}
 assert(calls==1);
 {phonevr::ScopeExit g([&]() noexcept {++calls;});g.run();g.run();}
 assert(calls==2);
 try{phonevr::ScopeExit g([&]() noexcept {++calls;});throw std::runtime_error("failure");}catch(const std::runtime_error&){}
 assert(calls==3);
}

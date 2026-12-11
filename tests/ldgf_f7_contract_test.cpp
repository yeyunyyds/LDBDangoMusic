// SPDX-License-Identifier: MIT
#include "../src/ldgf_f7_contract.hpp"
#include <cassert>
using namespace dango::ldgf_f7;
int main(){
 static_assert(sizeof(Witness)==36);
 Witness w{};
 assert(!valid(w));
 w.epoch=1;w.thread=1234;w.width=1920;w.height=1080;w.serial=1;
 assert(valid(w));
 w.flags=0;assert(!valid(w));w.flags=1;
 w.width=16384;assert(!valid(w));w.width=1920;
 Cadence g;
 assert(!g.take(0));
 assert(g.take(1));
 assert(!g.take(1));
 assert(!g.take(2));
 assert(g.take(46));
 for(unsigned i=3;i<=24;i++)assert(g.take(uint64_t(1)+45*(i-1)));
 assert(g.attempts==24);
 assert(!g.take(2000));
}

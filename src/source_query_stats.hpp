#pragma once
#include <cstdint>
namespace dango::query_stats {
struct Counts {
 uint64_t physical=0,optical=0,surface=0,scans=0,slots=0,classified=0,skipped=0,records=0;
 uint64_t directQueries=0,batchSetups=0,batchQueries=0,batchChecks=0,batchUsed=0,spatialQueries=0,spatialObjects=0,spatialFiltered=0,spatialAudits=0;
 uint64_t traces()const{return physical+optical+surface;}
 void add(const Counts& c){physical+=c.physical;optical+=c.optical;surface+=c.surface;scans+=c.scans;slots+=c.slots;classified+=c.classified;skipped+=c.skipped;records+=c.records;directQueries+=c.directQueries;batchSetups+=c.batchSetups;batchQueries+=c.batchQueries;batchChecks+=c.batchChecks;batchUsed+=c.batchUsed;spatialQueries+=c.spatialQueries;spatialObjects+=c.spatialObjects;spatialFiltered+=c.spatialFiltered;spatialAudits+=c.spatialAudits;}
};
inline thread_local Counts* active=nullptr;
struct Scope {
 Counts data;Counts* previous;
 Scope():previous(active){active=&data;}
 ~Scope(){active=previous;}
 Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};
}

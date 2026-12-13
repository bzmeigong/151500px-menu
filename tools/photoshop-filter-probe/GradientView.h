#pragma once
// Synchronous Photoshop automation event. Suites live only for one host call.
#include <windows.h>
#include <atomic>
#include <cmath>
#include "PIFilter.h"
#include "PIActionsPlugin.h"
#include "PITerminology.h"
#include "SPInterf.h"

namespace GradientView {
const SPBasicSuite* host;
const PSActionControlProcs* actions;
const PSActionDescriptorProcs* desc;
const PSActionReferenceProcs* refs;
std::atomic<bool> busy{false};

void check(SPErr e){if(e)throw e;}
void require(bool ok){if(!ok)throw SPErr(-50);}
template<class T> void acquire(const char* name,int v,const T*& p){
    const void* suite=nullptr;
    check(host->AcquireSuite(name,v,&suite));
    p=static_cast<const T*>(suite);
}
void close(){
    if(refs) host->ReleaseSuite(kPSActionReferenceSuite,kPSActionReferenceSuiteVersion);
    if(desc)host->ReleaseSuite(kPSActionDescriptorSuite,kPSActionDescriptorSuiteVersion);
    if(actions)host->ReleaseSuite(kPSActionControlSuite,kPSActionControlSuiteVersion);
    refs=nullptr;desc=nullptr;actions=nullptr;
}
struct D {
    PIActionDescriptor p=nullptr;
    ~D(){if(p)desc->Free(p);}
    D()=default;D(const D&)=delete;
};
struct R {
    PIActionReference p=nullptr;
    R(){check(refs->Make(&p));}
    ~R(){refs->Free(p);}
    R(const R&)=delete;
};
DescriptorTypeID id(const char* key){
    DescriptorTypeID result=0;
    check(actions->StringIDToTypeID(key,&result));return result;
}
int32 integer(PIActionDescriptor d,const char* key){
    int32 v=0;check(desc->GetInteger(d,id(key),&v));return v;
}
void getTarget(const char* kind,const char* property,D& d){
    R r;
    if(property)check(refs->PutProperty(r.p,id("property"),id(property)));
    check(refs->PutEnumerated(r.p,id(kind),id("ordinal"),id("targetEnum")));
    check(actions->Get(&d.p,r.p));
}
void changeView(bool zoom,double ratio=2.,double x=600.,double y=450.){
    const auto key=id(zoom?"zoom":"center");
    R target;D command,value,result;
    check(refs->PutProperty(target.p,id("property"),key));
    check(refs->PutEnumerated(target.p,id("document"),id("ordinal"),id("targetEnum")));
    check(desc->Make(&command.p));check(desc->Make(&value.p));
    check(desc->PutReference(command.p,id("null"),target.p));
    if(zoom){
        check(desc->PutUnitFloat(value.p,key,id("percentUnit"),ratio));
    }else{
        check(desc->PutUnitFloat(value.p,id("horizontal"),id("pixelsUnit"),x));
        check(desc->PutUnitFloat(value.p,id("vertical"),id("pixelsUnit"),y));
    }
    check(desc->PutObject(command.p,id("to"),zoom?key:id("paint"),value.p));
    check(actions->Play(&result.p,id("set"),command.p,plugInDialogSilent));
}
double zoomValue(){
    D property;
    getTarget("document","zoom",property);
    DescriptorUnitID unit=0;
    double ratio=0;
    check(desc->GetUnitFloat(property.p,id("zoom"),&unit,&ratio));
    require(unit==id("percentUnit") && ratio>=.5 && ratio<=4.);
    return ratio;
}

void pulse(double original){
    changeView(true,original+(original>3.99?-.0001:.0001));
    changeView(true,original);
    require(zoomValue()==original);
}
using Operation=void(*)(PIActionDescriptor);
SPErr run(PSActionsPlugInMessage* m, Operation execute){
    auto basic=m->d.basic;
    if(!m->actionParameters||!m->actionParameters->descriptor||busy.exchange(true))return paramErr;
    host=basic;
    SPErr result=kSPNoError;
    try{
        acquire(kPSActionControlSuite,kPSActionControlSuiteVersion,actions);
        acquire(kPSActionDescriptorSuite,kPSActionDescriptorSuiteVersion,desc);
        acquire(kPSActionReferenceSuite,kPSActionReferenceSuiteVersion,refs);
        execute(m->actionParameters->descriptor);
        m->actionParameters->recordInfo=plugInDialogSilent;
    }catch(SPErr e){result=e;}catch(...){result=paramErr;}
    close();host=nullptr;busy=false;
    return result;
}
}

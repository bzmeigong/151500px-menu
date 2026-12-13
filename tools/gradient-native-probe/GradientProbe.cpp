#include "../photoshop-filter-probe/GradientView.h"
#include <cstdio>
namespace {
using namespace GradientView;
int32 session=0,previous=0;
int32 step;
void verifyTarget(int32 doc,int32 layer,int32 nonce,D& active){
    step=10;
    D document;
    getTarget("document","documentID",document);
    require(integer(document.p,"documentID")==doc);
    step=11;
    getTarget("layer",nullptr,active);
    require(integer(active.p,"layerID")==layer);
    char name[96]={},expectedName[96]={};
    sprintf_s(expectedName,"PX8LI-%d-%d",int(session),int(nonce));
    check(desc->GetString(active.p,id("name"),name,sizeof(name)));
    require(strcmp(name,expectedName)==0);
}

// A view operation never writes layer data. Verify the target again on the
// Photoshop thread before each request. No compensating writes after errors.
void refreshView(int32 method){
    if(method==4){
        D command,result;
        check(desc->Make(&command.p));
        check(desc->PutEnumerated(command.p,keyState,typeState,enumRedrawComplete));
        check(actions->Play(&result.p,eventWait,command.p,plugInDialogSilent));
        return;
    }
    pulse(zoomValue());
}


void execute(PIActionDescriptor message){
    const auto token=integer(message,"labSession"),nonce=integer(message,"labFixture"),
        seq=integer(message,"labSeq"),doc=integer(message,"labDocument"),layer=integer(message,"labLayer"),
        mode=integer(message,"labStage"),refresh=integer(message,"labRefresh"),
        x=integer(message,"labX"),y=integer(message,"labY");
    require(integer(message,"labViewOnly")==1);
    require(token>0 && nonce>0 && doc>0 && layer>0 && seq>previous && mode>=0 && mode<=4 && (refresh==2||refresh==4));
    if(!session && !mode)session=token;
    require(session==token);
    previous=seq;
    D active;
    verifyTarget(doc,layer,nonce,active);
    if(mode==3){
        require(x>=5000 && x<=40000 && !y);
        changeView(true,x/10000.);
        require(zoomValue()==x/10000.);
    }else if(mode==4){
        require(x>=0 && x<=140000 && y>=0 && y<=105000);
        changeView(false,0,x/100.,y/100.);
    }else require(!x && !y);
    if(mode==1 || mode==2 || mode==4)refreshView(refresh);
    check(desc->PutInteger(message,id("labStep"),20));
    check(desc->PutInteger(message,id("labError"),0));
    check(desc->PutInteger(message,id("labMidpoint"),0));
    check(desc->PutInteger(message,id("labThread"),int32(GetCurrentThreadId())));
}
}
extern "C" __declspec(dllexport) SPErr SPAPI AutoPluginMain(const char* caller,const char* selector,void* message){
    auto m=static_cast<PSActionsPlugInMessage*>(message);
    if(!caller||!selector||!m||!m->d.basic)return paramErr;
    auto basic=m->d.basic;
    if(!basic->IsEqual(caller,kPSPhotoshopCaller)||!basic->IsEqual(selector,kPSDoIt))return kSPNoError;
    return GradientView::run(m,execute);
}

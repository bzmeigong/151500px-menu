#include <windows.h>
#include "PIFilter.h"
#include "PIActions.h"
#include "PIUXPSuite.h"
#include "SPInterf.h"
#ifdef FILTER_PROBE_REPLY
#include "GradientView.h"
#endif

namespace {
constexpr char receiver[] = "com.15100px.menu.filter-probe";

struct MessageSuites {
    const SPBasicSuite* basic = nullptr;
    const PsUXPSuite1* messaging = nullptr;
    const PSActionDescriptorProcs* descriptors = nullptr;
    SPPluginRef plugin = nullptr;
    DescriptorTypeID stageKey = 0, challengeKey = 0;

    SPErr open(const SPBasicSuite* host, SPPluginRef self) {
        basic = host;
        plugin = self;
        const void* suite = nullptr;
        auto status = basic->AcquireSuite(kPSUXPSuite, kPSUXPSuiteVersion1, &suite);
        if (status != kSPNoError) return status;
        messaging = static_cast<const PsUXPSuite1*>(suite);
        status = basic->AcquireSuite(kPSActionDescriptorSuite, kPSActionDescriptorSuiteVersion, &suite);
        if (status != kSPNoError) return status;
        descriptors = static_cast<const PSActionDescriptorProcs*>(suite);
        status = basic->AcquireSuite(kPSBasicActionControlSuite, kPSBasicActionControlSuiteVersion, &suite);
        if (status != kSPNoError) return status;
        const auto* actions = static_cast<const PSBasicActionControlProcs*>(suite);
        status = actions->StringIDToTypeID("textFilterProbeStage", &stageKey);
        if (status == kSPNoError) status = actions->StringIDToTypeID("textFilterProbeChallenge", &challengeKey);
        basic->ReleaseSuite(kPSBasicActionControlSuite, kPSBasicActionControlSuiteVersion);
        return status;
    }

    void close() {
        if (descriptors) basic->ReleaseSuite(kPSActionDescriptorSuite, kPSActionDescriptorSuiteVersion);
        if (messaging) basic->ReleaseSuite(kPSUXPSuite, kPSUXPSuiteVersion1);
        descriptors = nullptr;
        messaging = nullptr;
        basic = nullptr;
        plugin = nullptr;
    }

    SPErr send(int32 stage, int32 challenge) const {
        PIActionDescriptor message = nullptr;
        SPErr status = descriptors->Make(&message);
        if (status != kSPNoError) return status;
        status = descriptors->PutInteger(message, stageKey, stage);
        if (status == kSPNoError) status = descriptors->PutInteger(message, challengeKey, challenge);
        if (status == kSPNoError) status = messaging->SendUXPMessage(plugin, receiver, message);
        descriptors->Free(message);
        return status;
    }
};

#ifdef FILTER_PROBE_REPLY
// Only the synchronous Actions entry point touches the view. No SDK command
// is left queued when the modal owner receives its descriptor or shuts down.
void refreshGradient(PIActionDescriptor message) {
    using namespace GradientView;
    const auto token=integer(message,"pxViewToken"),seq=integer(message,"pxViewSequence"),
        doc=integer(message,"pxViewDocument"),layer=integer(message,"pxViewLayer"),
        mode=integer(message,"pxViewPhase");
    static int32 owner=0,previous=0,document=0,selected=0;
    require(token>0 && seq>0 && doc>0 && layer>0 && (mode==0||mode==1));
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    auto now=((ULONGLONG(ft.dwHighDateTime)<<32)|ft.dwLowDateTime)/10000-11644473600000ULL;
    auto stamp=1000LL*integer(message,"pxViewSeconds")+integer(message,"pxViewMillis");
    require(std::abs(static_cast<long long>(now)-stamp)<3000);
    if(mode)require(token==owner && document==doc && selected==layer && seq>previous);
    else require(seq==1 && token!=owner);
    D activeDoc,activeLayer;
    getTarget("document","documentID",activeDoc);
    require(integer(activeDoc.p,"documentID")==doc);
    getTarget("layer","layerID",activeLayer);
    require(integer(activeLayer.p,"layerID")==layer);
    auto zoom=zoomValue();
    owner=token;document=doc;selected=layer;previous=seq;
    if(mode)pulse(zoom);
    check(desc->PutInteger(message,id("pxViewReceipt"),seq));
    check(desc->PutInteger(message,id("pxViewVersion"),1));
}

MessageSuites session;
bool listening = false;

void reply(PIActionDescriptor message) {
    int32 stage = 0, challenge = 0;
    if (!listening || session.descriptors->GetInteger(message, session.stageKey, &stage) != kSPNoError ||
        session.descriptors->GetInteger(message, session.challengeKey, &challenge) != kSPNoError ||
        stage != 2 || challenge <= 0) return;
    session.send(3, challenge);
}
#endif
}

#ifdef FILTER_PROBE_REPLY
extern "C" __declspec(dllexport) SPErr SPAPI AutoPluginMain(
    const char* caller, const char* selector, void* message) {
    if (!message || !caller || !selector) return paramErr;
    const auto* input = static_cast<const SPMessageData*>(message);
    if (!input->basic || !input->self) return paramErr;
    if (input->basic->IsEqual(caller, kPSPhotoshopCaller) && input->basic->IsEqual(selector, kPSDoIt))
        return GradientView::run(static_cast<PSActionsPlugInMessage*>(message),refreshGradient);
    if (!input->basic->IsEqual(caller, kSPInterfaceCaller)) return kSPNoError;

    if (input->basic->IsEqual(selector, kSPInterfaceStartupSelector) && !listening) {
        auto status = session.open(input->basic, input->self);
        if (status == kSPNoError) status = session.messaging->AddUXPMessageListener(session.plugin, reply);
        if (status != kSPNoError) session.close();
        listening = status == kSPNoError;
        return status;
    }
    if (input->basic->IsEqual(selector, kSPInterfaceShutdownSelector) && listening) {
        listening = false;
        const auto status = session.messaging->RemoveUXPMessageListener(session.plugin);
        session.close();
        return status;
    }
    return kSPNoError;
}
#else
extern "C" __declspec(dllexport) void MACPASCAL PluginMain(
    const int16 selector, FilterRecordPtr filter, intptr_t*, int16* result) {
    if (!result) return;
    *result = noErr;
    if (selector != filterSelectorStart || !filter || !filter->sSPBasic || !filter->plugInRef) return;

    // Filter modules can be unloaded after Finish; never keep a listener here.
    MessageSuites call;
    auto status = call.open(filter->sSPBasic, static_cast<SPPluginRef>(filter->plugInRef));
    if (status == kSPNoError) status = call.send(1, static_cast<int32>(GetTickCount() & 0x7fffffff) | 1);
    call.close();
    if (status != kSPNoError) *result = paramErr;
}
#endif

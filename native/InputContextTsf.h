// Only the focused PS edit context is changed; never the global keyboard compartment.
#include <msctf.h>
#include <oleauto.h>
#include <olectl.h>

struct InputContextTsf : ITfThreadMgrEventSink,ITfCompartmentEventSink,ITfInputProcessorProfileActivationSink {
    ITfContext* context=nullptr;
    ITfThreadMgr* thread=nullptr;
    ITfCompartmentMgr* compartments=nullptr;
    ITfCompartment* keyboard=nullptr;
    VARIANT original{};
    TfClientId client=0;
    bool activated=false,changed=false;
    ITfSource *threadSource=nullptr,*keyboardSource=nullptr,*openSource=nullptr;
    ITfCompartment* openClose=nullptr;
    DWORD openCookie=TF_INVALID_COOKIE;
    unsigned lostContexts=0;
    static bool disconnected(HRESULT hr){return hr==E_UNEXPECTED || hr==TF_E_DISCONNECTED || hr==RPC_E_DISCONNECTED;}
    DWORD threadCookie=TF_INVALID_COOKIE,keyboardCookie=TF_INVALID_COOKIE;
    DWORD profileCookie=TF_INVALID_COOKIE;
    unsigned profileChanges=0;
    volatile LONG references=1;
    void (*notify)()=nullptr;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** value) override {
        if(!value)return E_POINTER;
        *value=nullptr;
        if(id==IID_IUnknown || id==IID_ITfThreadMgrEventSink)*value=static_cast<ITfThreadMgrEventSink*>(this);
        else if(id==IID_ITfCompartmentEventSink)*value=static_cast<ITfCompartmentEventSink*>(this);
        else if(id==IID_ITfInputProcessorProfileActivationSink)*value=static_cast<ITfInputProcessorProfileActivationSink*>(this);
        else return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&references);}
    // The pinned DLL owns the static sink's anchor reference until PS exits.
    ULONG STDMETHODCALLTYPE Release() override{return InterlockedDecrement(&references);}
    HRESULT signal(){if(notify)notify();return S_OK;}
    HRESULT STDMETHODCALLTYPE OnInitDocumentMgr(ITfDocumentMgr*) override{return signal();}
    HRESULT STDMETHODCALLTYPE OnUninitDocumentMgr(ITfDocumentMgr*) override{return signal();}
    HRESULT STDMETHODCALLTYPE OnSetFocus(ITfDocumentMgr*,ITfDocumentMgr*) override{return signal();}
    HRESULT STDMETHODCALLTYPE OnPushContext(ITfContext*) override{return signal();}
    HRESULT STDMETHODCALLTYPE OnPopContext(ITfContext*) override{return signal();}
    HRESULT STDMETHODCALLTYPE OnChange(REFGUID id) override{return (id==GUID_COMPARTMENT_KEYBOARD_DISABLED || id==GUID_COMPARTMENT_KEYBOARD_OPENCLOSE)?signal():S_OK;}
    HRESULT STDMETHODCALLTYPE OnActivated(DWORD,LANGID,REFCLSID,REFGUID,REFGUID,HKL,DWORD) override {
        ++profileChanges;
        return signal();
    }
    bool watching()const{return threadCookie!=TF_INVALID_COOKIE;}
    static bool unwatch(ITfSource*& source,DWORD& cookie) {
        if(!source)return true;
        if(cookie!=TF_INVALID_COOKIE) {
            const auto result=source->UnadviseSink(cookie);
            if(FAILED(result) && result!=CONNECT_E_NOCONNECTION &&
               !disconnected(result))return false;
        }
        source->Release();source=nullptr;cookie=TF_INVALID_COOKIE;return true;
    }
    static ITfContext* current(ITfThreadMgr** manager=nullptr,bool* queried=nullptr) {
        const auto library=GetModuleHandleW(L"msctf.dll");
        HRESULT(WINAPI*get)(ITfThreadMgr**)=nullptr;
        const auto address=library?GetProcAddress(library,"TF_GetThreadMgr"):nullptr;
        static_assert(sizeof(get)==sizeof(address));memcpy(&get,&address,sizeof(get));
        ITfThreadMgr* thread=nullptr;ITfDocumentMgr* document=nullptr;ITfContext* context=nullptr;
        if(queried)*queried=false;
        if(get && SUCCEEDED(get(&thread)) && thread) {
            auto hr=thread->GetFocus(&document);
            if(SUCCEEDED(hr) && document){hr=document->GetTop(&context);document->Release();}
            if(queried)*queried=SUCCEEDED(hr);
            if(manager)*manager=thread;else thread->Release();
        }
        return context;
    }
    static bool available(){const auto context=current();if(context)context->Release();return context!=nullptr;}
    enum class Composition { Unavailable, Unknown, Idle, Active };
    static Composition composition() {
        auto focused=current();
        if(!focused)return Composition::Unavailable;
        ITfContextComposition* compositions=nullptr;
        const auto queried=focused->QueryInterface(IID_ITfContextComposition,reinterpret_cast<void**>(&compositions));
        focused->Release();
        if(queried==E_NOINTERFACE)return Composition::Unavailable;
        if(FAILED(queried) || !compositions)return Composition::Unknown;
        IEnumITfCompositionView* enumerator=nullptr;
        const auto opened=compositions->EnumCompositions(&enumerator);
        compositions->Release();
        if(FAILED(opened) || !enumerator)return Composition::Unknown;
        ITfCompositionView* view=nullptr;
        ULONG count=0;
        const auto next=enumerator->Next(1,&view,&count);
        enumerator->Release();
        const bool active=next==S_OK && count==1 && view;
        if(view)view->Release();
        if(active)return Composition::Active;
        return next==S_FALSE && !count?Composition::Idle:Composition::Unknown;
    }
    bool disabled()const {
        if(!keyboard)return false;
        VARIANT value{};const bool ok=SUCCEEDED(keyboard->GetValue(&value)) && value.vt==VT_I4 && value.lVal==1;VariantClear(&value);return ok;
    }
    enum class State { NotDisabled, DisabledVerified, NoTsfContext };
    State state()const {
        bool queried=false;
        auto focused=current(nullptr,&queried);
        if(!focused)return queried && watching()?State::NoTsfContext:State::NotDisabled;
        IUnknown *expected=nullptr,*actual=nullptr;
        const bool same=context && SUCCEEDED(context->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&expected))) &&
            SUCCEEDED(focused->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&actual))) && expected==actual;
        if(expected)expected->Release();
        if(actual)actual->Release();
        focused->Release();
        return same && disabled()?State::DisabledVerified:State::NotDisabled;
    }
    bool currentDisabled()const{return state()==State::DisabledVerified;}
    int openValue()const {
        VARIANT v{};
        const int result=openClose && SUCCEEDED(openClose->GetValue(&v)) && v.vt==VT_I4 ? int(v.lVal!=0) : -1;
        VariantClear(&v);return result;
    }
    bool watchThread() {
        if(watching())return true;
        if(!thread){
            auto focused=current(&thread);
            if(focused)focused->Release();
        }
        if(!thread)return false;
        if(!activated){
            if(FAILED(thread->Activate(&client)))return false;
            activated=true;
        }
        if(!threadSource && FAILED(thread->QueryInterface(IID_ITfSource,reinterpret_cast<void**>(&threadSource))))return false;
        if(FAILED(threadSource->AdviseSink(IID_ITfThreadMgrEventSink,static_cast<ITfThreadMgrEventSink*>(this),&threadCookie)))return false;
        threadSource->AdviseSink(IID_ITfInputProcessorProfileActivationSink,static_cast<ITfInputProcessorProfileActivationSink*>(this),&profileCookie);
        ITfCompartmentMgr* manager=nullptr;
        if(SUCCEEDED(thread->QueryInterface(IID_ITfCompartmentMgr,reinterpret_cast<void**>(&manager)))){
            if(SUCCEEDED(manager->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE,&openClose)) && openClose &&
               SUCCEEDED(openClose->QueryInterface(IID_ITfSource,reinterpret_cast<void**>(&openSource))))
                openSource->AdviseSink(IID_ITfCompartmentEventSink,static_cast<ITfCompartmentEventSink*>(this),&openCookie);
            manager->Release();
        }
        return true;
    }
    bool start() {
        if(!watchThread())return false;
        if(currentDisabled())return true;
        if(!restoreContext())return false;
        context=current();
        if(!context)return true; // IMM-only focus is observed until TSF supplies a context.
        if(FAILED(context->QueryInterface(IID_ITfCompartmentMgr,reinterpret_cast<void**>(&compartments))) ||
           FAILED(compartments->GetCompartment(GUID_COMPARTMENT_KEYBOARD_DISABLED,&keyboard)) ||
           !keyboard || FAILED(keyboard->GetValue(&original)) || (original.vt!=VT_EMPTY && original.vt!=VT_I4) ||
           FAILED(keyboard->QueryInterface(IID_ITfSource,reinterpret_cast<void**>(&keyboardSource))) ||
           FAILED(keyboardSource->AdviseSink(IID_ITfCompartmentEventSink,static_cast<ITfCompartmentEventSink*>(this),&keyboardCookie)))return false;
        VARIANT value{};value.vt=VT_I4;value.lVal=1;
        if(FAILED(keyboard->SetValue(client,&value)))return false;
        changed=true;
        return disabled();
    }
    bool keyboardInvalidated() const {
        VARIANT value{};
        const bool invalidated=keyboard && disconnected(keyboard->GetValue(&value));
        VariantClear(&value);
        return invalidated;
    }
    bool restoreValue() {
        // ClearCompartment invalidates existing interfaces, including the one
        // retained for notifications. Always verify through the saved context's
        // compartment manager, including retries after a failed readback.
        ITfCompartment* live=nullptr;
        const auto fetched=compartments->GetCompartment(GUID_COMPARTMENT_KEYBOARD_DISABLED,&live);
        if(disconnected(fetched)){++lostContexts;return true;}
        if(FAILED(fetched) || !live)return false;
        VARIANT value{};
        const auto read=live->GetValue(&value);
        const bool ours=SUCCEEDED(read) && value.vt==VT_I4 && value.lVal==1;
        const bool alreadyOriginal=ours && original.vt==VT_I4 && original.lVal==1;
        VariantClear(&value);
        // A compartment recreated by Photoshop or its IME owns its own value.
        const bool needsRestore=ours && !alreadyOriginal && !keyboardInvalidated();
        HRESULT result=S_OK;
        if(needsRestore) {
            result=original.vt==VT_EMPTY?compartments->ClearCompartment(client,GUID_COMPARTMENT_KEYBOARD_DISABLED):live->SetValue(client,&original);
        }
        live->Release();
        if(disconnected(read) || disconnected(result)){++lostContexts;return true;}
        if(FAILED(read) || FAILED(result))return false;
        if(!needsRestore)return true;
        live=nullptr;
        const auto reopened=compartments->GetCompartment(GUID_COMPARTMENT_KEYBOARD_DISABLED,&live);
        if(disconnected(reopened)){++lostContexts;return true;}
        if(FAILED(reopened) || !live)return false;
        const auto verified=live->GetValue(&value);
        live->Release();
        const bool same=SUCCEEDED(verified) && value.vt==original.vt && (value.vt==VT_EMPTY || value.lVal==original.lVal);
        VariantClear(&value);
        if(disconnected(verified)){++lostContexts;return true;}
        return same;
    }
    bool restoreContext() {
        if(changed && !restoreValue())return false;
        changed=false;
        if(!unwatch(keyboardSource,keyboardCookie))return false;
        if(keyboard)keyboard->Release();
        if(compartments)compartments->Release();
        if(context)context->Release();
        keyboard=nullptr;compartments=nullptr;context=nullptr;VariantClear(&original);return true;
    }
    bool restore() {
        if(!restoreContext())return false;
        if(profileCookie!=TF_INVALID_COOKIE){
            const auto hr=threadSource->UnadviseSink(profileCookie);
            if(FAILED(hr) && hr!=CONNECT_E_NOCONNECTION && !disconnected(hr))return false;
            profileCookie=TF_INVALID_COOKIE;
        }
        if(!unwatch(openSource,openCookie) || !unwatch(threadSource,threadCookie))return false;
        if(openClose){openClose->Release();openClose=nullptr;}
        if(activated){
            const auto hr=thread->Deactivate();
            if(FAILED(hr) && !disconnected(hr))return false;
            activated=false;
        }
        if(thread)thread->Release();
        thread=nullptr;client=0;return true;
    }
};

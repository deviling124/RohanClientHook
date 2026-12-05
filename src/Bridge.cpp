#include "Bridge.h"
#include "AhkWindow.h"
#include "CustomEvents/EventNotice.h"
#include "EventShop/EventShopWindow.h"
#include "DropBuff/DropBuffHud.h"
#include "CollectionBook/CollectionBookClient.h"
#include "Inspect/InspectClient.h"
#include "BossCheck/BossCheckClient.h"
#include "FeaturePackets/BossAdapter.h"
#include "ItemTooltip/TierStore.h"
#include "QuestBoard/QuestBoardClient.h"
#include "QuestBoard/QuestPassClient.h"
#include "CostumeEffect/CostumeClient.h"
#include "EventManager/EventInviteStore.h"
#include "detours.h"
#include "../shared/GlobalChatWire.h"
#include "../shared/HunterKitStopProtocol.h"
#include <intrin.h>
#include <atomic>
#include <array>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#ifdef AHK_BRIDGE_TESTING
#include "BridgeTest.h"
#endif

namespace {
using SendFn=int(__thiscall*)(void*,int,void*,unsigned,unsigned);
using IngressFn=void(__thiscall*)(void*,unsigned,void*,void*,unsigned,unsigned,unsigned,unsigned,
                                unsigned,unsigned,unsigned,void*,void*,unsigned);
auto sendOriginal=reinterpret_cast<SendFn>(0x407f50);
auto ingressOriginal=reinterpret_cast<IngressFn>(0x5ea790);
std::mutex queueMutex;
std::deque<std::string> incoming,outgoing;
std::atomic<void(*)()> attackedByPlayer{nullptr};
std::atomic<bool> openRequested{false};
std::atomic<bool> shopRequested{false};
std::atomic<bool> bookRequested{false};
std::atomic<bool> costumeRequested{false};   // `.costume`
std::atomic<bool> questRequested{false};     // `.quests`
std::string pendingInspect;          // name typed after `.inspect`, guarded by queueMutex
std::atomic<bool> inspectUsage{false}; // `.inspect` without a name
std::atomic<bool> bossRequested{false}; // the Boss Check window was requested (the minimap skull button)
bool pendingInspectSlots=false;       // `.inspect <name> slots`, guarded by queueMutex
std::atomic<bool> sessionResetRequested{false};
std::atomic<DWORD> gameThread{0};
std::array<unsigned char,21> sayPrefix{};
std::atomic<void*> connection{nullptr};
std::atomic<unsigned> character{0};
std::atomic<bool> prefixReady{false};
// Set only when the runtime owns a drop-buff countdown: then any Say also teaches the Say header.
std::atomic<bool> learnFromChat{false};
HWND gameHwnd=nullptr;
#ifdef AHK_BRIDGE_TESTING
void* testConnection=nullptr;
unsigned testCharacter=0,testMetadataA=0,testMetadataB=0;
thread_local void* testCaller=nullptr;
#endif

bool ReadString(void* object,char* output,std::size_t capacity,std::size_t& length) {
    __try {
        if(!object || !output || !capacity) return false;
        const auto* p=static_cast<unsigned char*>(object);
        unsigned size=0,storage=0;
        std::memcpy(&size,p+0x14,4);std::memcpy(&storage,p+0x18,4);
        if(size>=capacity || size>storage) return false;
        const char* source=reinterpret_cast<const char*>(p+4);
        if(storage>=16) std::memcpy(&source,p+4,4);
        std::memcpy(output,source,size);output[size]=0;length=size;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
bool ReadSay(void* body,char* output,short& length,unsigned char* prefix) {
    __try {
        if(!body) return false;
        const auto* p=static_cast<unsigned char*>(body);
        std::memcpy(&length,p+14,2);
        if(length<1 || length>160) return false;
        std::memcpy(output,p+21,length);output[length]=0;
        std::memcpy(prefix,p,21);return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
bool Current(void*& current,unsigned& id) {
#ifdef AHK_BRIDGE_TESTING
    current=testConnection;id=testCharacter;
    return current && id;
#else
    __try {
        current=*reinterpret_cast<void**>(0xd3ab54);
        const auto* player=*reinterpret_cast<unsigned char**>(0xd3ffc0);
        if(!current || !player) return false;
        std::memcpy(&id,player+8,4);return id!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
#endif
}
bool Metadata(unsigned& a,unsigned& b) {
#ifdef AHK_BRIDGE_TESTING
    a=testMetadataA;b=testMetadataB;return true;
#else
    __try {
        a=*reinterpret_cast<unsigned*>(0xd7b8e8);b=*reinterpret_cast<unsigned*>(0xd7b8ec);
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
#endif
}
bool IsOpenCommand(const char* text,short length) {
    while(length && (text[length-1]==' ' || text[length-1]=='\0')) --length;
    return length==4 && text[0]=='.' && (text[1]=='a'||text[1]=='A') &&
        (text[2]=='h'||text[2]=='H') && (text[3]=='k'||text[3]=='K');
}
// `.inspect <name>`: a local command (never sent as chat). `name` is the first word after it; empty when none was given.
bool IsInspectCommand(const char* text,short length,std::string& name) {
    while(length && (text[length-1]==' ' || text[length-1]=='\0')) --length;
    if(length<8 || _strnicmp(text,".inspect",8)!=0 || (length>8 && text[8]!=' ')) return false;
    name.clear();
    short i=8;
    while(i<length && text[i]==' ') ++i;
    while(i<length && text[i]!=' ') name+=text[i++];
    return true;
}
// `.inspect <name> slots` also lists the equipment slots that hold something (to find where an item type sits).
bool InspectWantsSlots(const char* text,short length) {
    while(length && (text[length-1]==' ' || text[length-1]=='\0')) --length;
    return length>=6 && _strnicmp(text+length-6," slots",6)==0;
}
bool IsShopCommand(const char* text,short length) {
    while(length && (text[length-1]==' ' || text[length-1]=='\0')) --length;
    return length==7 && _strnicmp(text,".epshop",7)==0;
}
bool IsQuestsCommand(const char* text,short length) {
    while(length && (text[length-1]==' ' || text[length-1]=='\0')) --length;
    return length==7 && _strnicmp(text,".quests",7)==0;
}
bool IsCostumeCommand(const char* text,short length) {
    while(length && (text[length-1]==' ' || text[length-1]=='\0')) --length;
    return length==8 && _strnicmp(text,".costume",8)==0;
}
// Remembers the connection and the 21-byte Say header so queued commands can be sent as Say later.
void Learn(void* self,unsigned id,const unsigned char* prefix) {
    std::lock_guard<std::mutex> guard(queueMutex);
    const bool changed=!prefixReady.load() || connection.load()!=self || character.load()!=id;
    if(changed) {
        outgoing.clear();incoming.clear();sessionResetRequested=true;
    }
    connection=self;character=id;prefixReady=true;
    std::memcpy(sayPrefix.data(),prefix,21);
    gameThread=GetCurrentThreadId();
}
int __fastcall Send(void* self,void*,int opcode,void* body,unsigned a,unsigned b) {
    if(opcode==0x1f03) {
        char text[161]{};short length=0;unsigned char prefix[21]{};
        if(ReadSay(body,text,length,prefix)) {
            std::string inspectName;
            const bool inspect=IsInspectCommand(text,length,inspectName);
            const bool command=IsOpenCommand(text,length) || IsShopCommand(text,length) || IsCostumeCommand(text,length) || IsQuestsCommand(text,length) || inspect;
            void* current=nullptr;unsigned id=0;
            if(Current(current,id) && current==self && (command || learnFromChat.load())) {
                // With the countdown active any ordinary Say teaches the header, so the background
                // poll needs no typed command. Without it only the explicit commands do.
                Learn(self,id,prefix);
                if(command) {
                    if(inspect) {
                        std::lock_guard<std::mutex> guard(queueMutex);
                        pendingInspect=inspectName;
                        pendingInspectSlots=InspectWantsSlots(text,length);
                        if(inspectName.empty()) inspectUsage=true;
                    }
                    else if(IsShopCommand(text,length)) shopRequested=true;
                    else if(IsCostumeCommand(text,length)) costumeRequested=true;
                    else if(IsQuestsCommand(text,length)) questRequested=true;
                    else openRequested=true;
                    return 0; // Local command: do not broadcast .ahk into chat.
                }
            }
        }
    }
    return sendOriginal(self,opcode,body,a,b);
}
void __fastcall Ingress(void* self,void*,unsigned mode,void* text,void* name,unsigned sender,
                       unsigned a,unsigned b,unsigned c,unsigned d,unsigned e,unsigned f,
                       void* links,void* linkObject,unsigned count) {
    // Bind the machine reply to the native Shout decoder, mode and server sender.
#ifdef AHK_BRIDGE_TESTING
    const auto caller=testCaller;
#else
    const auto caller=_ReturnAddress();
#endif
    // ChatSubmit can add a local Say echo after its native send returns.
    // Suppress only our own consumed open command on that verified call site.
    if(caller==reinterpret_cast<void*>(0x5ece1e) && mode==0) {
        char local[161]{};std::size_t length=0;
        if(ReadString(text,local,sizeof local,length)) {
            if(sender==character.load() && Bridge::SessionMatches() &&
               (IsOpenCommand(local,static_cast<short>(length)) || IsShopCommand(local,static_cast<short>(length)) ||
                IsCostumeCommand(local,static_cast<short>(length)) || IsQuestsCommand(local,static_cast<short>(length)) ||
                [&]{std::string ignored;return IsInspectCommand(local,static_cast<short>(length),ignored);}())) return;
            void* current=nullptr;
            unsigned id=0;
            std::string_view message;
            if(GlobalChatWire::Parse({local,length},message)!=GlobalChatWire::Channel::None &&
               Current(current,id) && sender==id) return;
        }
    }
    // Handled here, not queued: it must work before the player has chatted, and also while no frame is drawn.
    if(caller==reinterpret_cast<void*>(0x402f14) && mode==3 && sender==0) {
        char message[32]{},source[32]{};std::size_t n=0,s=0;
        if(ReadString(name,source,sizeof source,s) && std::string_view(source,s)==HunterKitStopWire::Source &&
           ReadString(text,message,sizeof message,n) && std::string_view(message,n)==HunterKitStopWire::Stop) {
            if(const auto handler=attackedByPlayer.load()) handler();
            return;
        }
        // Quest Board kill progress arrives unasked, often before the player has typed anything (no Say header learned yet), so it
        // is taken without the session check. Only the display line (QuestWire::ParseProgress validates it); it sends nothing back.
        char progress[256]{};std::size_t p=0;
        if(ReadString(name,source,sizeof source,s) && std::string_view(source,s)=="[QuestBoard]" &&
           ReadString(text,progress,sizeof progress,p) && std::string_view(progress,p).substr(0,10)=="QST1 prog ") {
            std::lock_guard<std::mutex> guard(queueMutex);
            try {if(incoming.size()<32) incoming.emplace_back(progress,p);} catch(...) {}
            return;
        }
    }
    if(caller==reinterpret_cast<void*>(0x402f14) && mode==3 && sender==0 && Bridge::SessionMatches()) {
        char message[256]{},source[32]{};std::size_t n=0,s=0;
        if(ReadString(text,message,sizeof message,n) && ReadString(name,source,sizeof source,s) &&
           ((s==12 && std::memcmp(source,"[AdvancedHK]",12)==0 && n>=7 && std::memcmp(message,"AHKUI1 ",7)==0) ||
            (s==11 && std::memcmp(source,"[EventShop]",11)==0 && n>=5 && std::memcmp(message,"EPS1 ",5)==0) ||
            (s==16 && std::memcmp(source,"[CollectionBook]",16)==0 && n>=5 && std::memcmp(message,"CBK1 ",5)==0) ||
            (s==9 && std::memcmp(source,"[Inspect]",9)==0 && n>=5 && std::memcmp(message,"INS1 ",5)==0) ||
            (s==11 && std::memcmp(source,"[BossCheck]",11)==0 && n>=5 && std::memcmp(message,"BOS1 ",5)==0) ||
            (s==12 && std::memcmp(source,"[QuestBoard]",12)==0 && n>=5 && std::memcmp(message,"QST1 ",5)==0) ||
            (s==CostumeWire::Source.size() && std::memcmp(source,CostumeWire::Source.data(),s)==0 &&
             n>=CostumeWire::ReplyPrefix.size() && std::memcmp(message,CostumeWire::ReplyPrefix.data(),CostumeWire::ReplyPrefix.size())==0) ||
            (s==DropBuffWire::Source.size() && std::memcmp(source,DropBuffWire::Source.data(),s)==0 &&
             n>=DropBuffWire::Prefix.size() && std::memcmp(message,DropBuffWire::Prefix.data(),DropBuffWire::Prefix.size())==0))) {
            std::lock_guard<std::mutex> guard(queueMutex);
            // A Quest Pass answer is one line per reward (up to 200), all in one server tick.
            const std::size_t room=std::memcmp(message,"QST1 ",5)==0?256:32;
            try {if(incoming.size()<room) incoming.emplace_back(message,n);} catch(...) {}
            return;
        }
    }
    ingressOriginal(self,mode,text,name,sender,a,b,c,d,e,f,links,linkObject,count);
}
}

namespace Bridge {
LONG Attach() {
    LONG error=DetourAttach(&reinterpret_cast<PVOID&>(sendOriginal),reinterpret_cast<PVOID>(Send));
    if(error==NO_ERROR) error=DetourAttach(&reinterpret_cast<PVOID&>(ingressOriginal),reinterpret_cast<PVOID>(Ingress));
    return error;
}
void SetAttackedByPlayerHandler(void (*handler)()) {attackedByPlayer=handler;}
bool SessionMatches() {
    void* current=nullptr;unsigned id=0;
    return prefixReady.load() && Current(current,id) && current==connection.load() && id==character.load();
}
bool TakeBookRequest() {return bookRequested.exchange(false);}
// Builds the 21-byte Say header the way the game does (ChatSubmit 0x5ec4d4): character id, then two pure table lookups of the
// chat type word at 0xd419f8 (0x4be240, 0x4be320), the length word and zeros. This lets the book talk to the server without the
// player having typed anything first.
void RequestBook() {
    bookRequested=true;
#ifndef AHK_BRIDGE_TESTING
    void* current=nullptr;unsigned id=0;
    if(prefixReady.load() || !Current(current,id)) return;
    __try {
        const unsigned word=*reinterpret_cast<const unsigned short*>(0xd419f8);
        const unsigned a=reinterpret_cast<unsigned(__cdecl*)(unsigned)>(0x4be240)(word);
        const unsigned b=reinterpret_cast<unsigned(__cdecl*)(unsigned)>(0x4be320)(a);
        unsigned char prefix[21]{};
        std::memcpy(prefix,&id,4);std::memcpy(prefix+4,&b,4);
        const unsigned short low=static_cast<unsigned short>(a);
        std::memcpy(prefix+12,&low,2);
        Learn(current,id,prefix);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
#endif
}
// Same header building as RequestBook, in its own function (a __try cannot live next to the lock guard).
void LearnHeaderNow() {
#ifndef AHK_BRIDGE_TESTING
    void* current=nullptr;unsigned id=0;
    if(prefixReady.load() || !Current(current,id)) return;
    __try {
        const unsigned word=*reinterpret_cast<const unsigned short*>(0xd419f8);
        const unsigned a=reinterpret_cast<unsigned(__cdecl*)(unsigned)>(0x4be240)(word);
        const unsigned b=reinterpret_cast<unsigned(__cdecl*)(unsigned)>(0x4be320)(a);
        unsigned char prefix[21]{};
        std::memcpy(prefix,&id,4);std::memcpy(prefix+4,&b,4);
        const unsigned short low=static_cast<unsigned short>(a);
        std::memcpy(prefix+12,&low,2);
        Learn(current,id,prefix);
    } __except(EXCEPTION_EXECUTE_HANDLER) {}
#endif
}
void RequestInspect(const char* name) {
    if(!name || !*name) return;
    {std::lock_guard<std::mutex> guard(queueMutex);pendingInspect=name;pendingInspectSlots=false;}
    LearnHeaderNow();
}
bool TakeBossRequest() {return bossRequested.exchange(false);}
bool TakeQuestRequest() {return questRequested.exchange(false);}
void OpenBossCheck() {bossRequested=true;LearnHeaderNow();}
void LearnSayHeader() {LearnHeaderNow();}
void Pump() {
    if(GetCurrentThreadId()!=gameThread || !SessionMatches()) return;
    // One small ordered snapshot (10 messages max) on the original game thread.
    std::deque<std::string> commands;
    std::array<unsigned char,21> prefix;
    {std::lock_guard<std::mutex> guard(queueMutex);commands.swap(outgoing);prefix=sayPrefix;}
    for(const auto& command:commands) {
        if(!SessionMatches()) break;
        if(command.empty() || command.size()>160 ||
           (command.compare(0,8,".ahkui1 ")!=0 && command.compare(0,6,".eps1 ")!=0 && command.compare(0,6,".cbk1 ")!=0 &&
            command.compare(0,6,".ins1 ")!=0 && command.compare(0,6,".bos1 ")!=0 && command.compare(0,6,".cos1 ")!=0 && command.compare(0,6,".qst1 ")!=0 &&
            command.compare(0,EventManagerWire::JoinPrefix.size(),EventManagerWire::JoinPrefix)!=0 && command!=DropBuffWire::PollCommand)) continue;
        // A packet when the server agreed to it, otherwise the chat command as before.
        if(FeaturePackets::Shared().SendLine(command)) continue;
        std::array<unsigned char,181> body{};
        std::memcpy(body.data(),prefix.data(),21);
        const short length=static_cast<short>(command.size());
        std::memcpy(body.data()+14,&length,2);
        std::memset(body.data()+16,0,5); // no item-link payload or link flags
        std::memcpy(body.data()+21,command.data(),command.size());
        // Preserve the verified native send route/serializer and session arguments.
        unsigned a=0,b=0;
        if(!Metadata(a,b)) break;
        sendOriginal(connection.load(),0x1f03,body.data(),a,b);
    }
}
void Disconnect(AhkWindow& window,EventShopWindow* shop,DropBuffHud* hud) {
    if(shop) shop->ResetSession();
    if(hud) hud->Reset();
    CollectionBookClient::Shared().Reset();bookRequested=false;InspectClient::Shared().Reset();BossCheckClient::Shared().Reset();QuestBoardClient::Shared().Reset();QuestPassClient::Shared().Reset();questRequested=false;CostumeClient::Shared().Reset();costumeRequested=false;
    shopRequested=false;
    window.ResetSession();prefixReady=false;openRequested=false;sessionResetRequested=false;
    connection=nullptr;character=0;gameThread=0;
    std::lock_guard<std::mutex> guard(queueMutex);
    incoming.clear();outgoing.clear();
}
void Frame(AhkWindow& window,HWND hwnd,EventShopWindow* shop,DropBuffHud* hud) {
    gameHwnd=hwnd;
    if(hud) learnFromChat=true;
    if(sessionResetRequested.exchange(false)) {CollectionBookClient::Shared().Reset();window.ResetSession();if(shop) shop->ResetSession();if(hud) hud->Reset();}
    if(openRequested.exchange(false)) {if(shop) shop->Close();window.Open();}
    if(shopRequested.exchange(false) && shop) shop->Open();
    if((window.Visible() || (shop && shop->Visible()) || prefixReady.load()) && !SessionMatches()) Disconnect(window,shop,hud);
    {
        void* current=nullptr;unsigned id=0;
        FeaturePackets::Shared().Tick(Current(current,id),FeaturePackets::ChannelActive());
        // Weapon tier bonus table: asked from the server once per connection, for the tier bonus window.
        if(!FeaturePackets::Shared().Supports(FeatureWire::TierTable)) TierPanel::Table().Reset();
        else if(Current(current,id) && TierPanel::Table().Wanted(GetTickCount64()))
            FeaturePackets::Shared().Send({FeatureWire::TierTable,TierWire::Version,TierWire::Request,1},{});
    }
    std::deque<std::string> replies;
    {std::lock_guard<std::mutex> guard(queueMutex);replies.swap(incoming);}
    // Replies that came as packets join the lines that came as chat.
    for(const auto& message:FeaturePackets::Shared().Take()) {
        if(message.header.feature==FeatureWire::BossCheck) {
            for(auto& line:FeaturePackets::BossLines(message)) replies.push_back(std::move(line));
        } else if(message.header.feature==FeatureWire::TierTable) {
            if(message.header.version==TierWire::Version && message.header.message==TierWire::Table) TierPanel::Table().Accept(message.payload);
        } else {
            auto line=FeaturePackets::Link::ReplyLine(message);
            if(!line.empty()) replies.push_back(std::move(line));
        }
    }
    for(const auto& reply:replies) {
        if(reply.compare(0,5,"EPS1 ")==0) {if(shop) shop->Receive(reply);}
        else if(reply.compare(0,5,"CBK1 ")==0) CollectionBookClient::Shared().Receive(reply);
        else if(reply.compare(0,5,"INS1 ")==0) InspectClient::Shared().Receive(reply);
        else if(reply.compare(0,5,"BOS1 ")==0) BossCheckClient::Shared().Receive(reply);
        else if(reply.compare(0,5,"QST1 ")==0) {QuestBoardClient::Shared().Receive(reply);QuestPassClient::Shared().Receive(reply);}
        else if(reply.compare(0,5,"COS1 ")==0) CostumeClient::Shared().Receive(reply,GetTickCount64());
        else if(reply.compare(0,DropBuffWire::Prefix.size(),DropBuffWire::Prefix)==0) {if(hud) hud->Receive(reply);}
        else window.Receive(reply);
    }
    auto commands=window.TakeCommands();
    if(SessionMatches()) {
        auto& costume=CostumeClient::Shared();
        if(costumeRequested.exchange(false)) {if(shop) shop->Close();window.Close();costume.Open(GetTickCount64());}
        costume.Tick(GetTickCount64());
        for(auto& command:costume.TakeCommands()) commands.push_back(std::move(command));
        // Inspect: start the request typed as `.inspect <name>`, report a refused one, move on the timeout.
        std::string pending;
        bool wantSlots=false;
        {std::lock_guard<std::mutex> guard(queueMutex);pending.swap(pendingInspect);wantSlots=pendingInspectSlots;pendingInspectSlots=false;}
        auto& inspect=InspectClient::Shared();
        if(inspectUsage.exchange(false)) EventNotice::ShowLocal("[Inspect] Usage: .inspect <player name>");
        else if(!pending.empty() && (inspect.SetDebug(wantSlots),!inspect.Request(pending,GetTickCount64())))
            EventNotice::ShowLocal((std::string("[Inspect] ")+InspectClient::ErrorText(inspect.rejected())).c_str());
        inspect.Tick(GetTickCount64());
        for(auto& command:inspect.TakeCommands()) commands.push_back(std::move(command));
        auto& boss=BossCheckClient::Shared();
        boss.Tick(GetTickCount64());
        // A packet when the server agreed to it, otherwise the chat command as before.
        for(auto& command:boss.TakeCommands())
            if(!FeaturePackets::SendBoss(FeaturePackets::Shared(),command)) commands.push_back(std::move(command));
        auto& quests=QuestBoardClient::Shared();
        quests.Tick(GetTickCount64());
        for(auto& command:quests.TakeCommands()) commands.push_back(std::move(command));
        auto& pass=QuestPassClient::Shared();
        pass.Tick(GetTickCount64());
        for(auto& command:pass.TakeCommands()) commands.push_back(std::move(command));
        for(auto& command:EventManager::Invites().TakeCommands()) commands.push_back(std::move(command));
        auto& book=CollectionBookClient::Shared();
        book.Tick(GetTickCount64());
        for(auto& command:book.TakeCommands()) commands.push_back(std::move(command));
    }
    if(shop) {
        auto extra=shop->TakeCommands();
        for(auto& command:extra) commands.push_back(std::move(command));
        const auto notice=shop->TakeChatNotice();
        if(!notice.empty() && SessionMatches()) EventNotice::ShowLocal(("[Event Shop] " + notice).c_str());
        if(shop->Visible() && window.Visible()) window.Close();
    }
    if(hud && SessionMatches() && hud->PollDue()) commands.emplace_back(DropBuffWire::PollCommand);
    if(!commands.empty() && SessionMatches()) {
        std::lock_guard<std::mutex> guard(queueMutex);
        if(outgoing.size()+commands.size()<=32)
            for(auto& command:commands) outgoing.emplace_back(std::move(command));
    }
    if(GetCurrentThreadId()==gameThread) Pump();
    else if(!commands.empty()) PostMessageW(gameHwnd,WM_APP+0x391,0,0);
}
#ifdef AHK_BRIDGE_TESTING
namespace Test {
void Configure(void* current,unsigned id,unsigned a,unsigned b,NativeSend sender,NativeIngress receiver) {
    std::lock_guard<std::mutex> guard(queueMutex);
    incoming.clear();outgoing.clear();openRequested=false;shopRequested=false;bookRequested=false;sessionResetRequested=false;gameThread=0;
    prefixReady=false;learnFromChat=false;connection=nullptr;character=0;sayPrefix.fill(0);gameHwnd=nullptr;
    testConnection=current;testCharacter=id;testMetadataA=a;testMetadataB=b;
    sendOriginal=sender;ingressOriginal=receiver;
}
void Session(void* current,unsigned id) {testConnection=current;testCharacter=id;}
int Submit(void* self,int opcode,void* body,unsigned a,unsigned b) {return Send(self,nullptr,opcode,body,a,b);}
void Receive(void* caller,void* self,unsigned mode,void* text,void* name,unsigned sender,
             unsigned a,unsigned b,unsigned c,unsigned d,unsigned e,unsigned f,void* links,void* object,unsigned count) {
    testCaller=caller;
    Ingress(self,nullptr,mode,text,name,sender,a,b,c,d,e,f,links,object,count);
    testCaller=nullptr;
}
std::size_t Incoming() {std::lock_guard<std::mutex> guard(queueMutex);return incoming.size();}
std::size_t Outgoing() {std::lock_guard<std::mutex> guard(queueMutex);return outgoing.size();}
}
#endif
}

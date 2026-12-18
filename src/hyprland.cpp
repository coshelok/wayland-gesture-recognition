#include <wgr/window_control.hpp>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <unistd.h>
#include <cerrno>
#include <chrono>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace wgr {
namespace {
using Clock=std::chrono::steady_clock;
struct Fd {
    int value=-1;
    ~Fd() { if(value>=0) close(value); }
};
std::string_view trim(std::string_view s) {
    auto p=s.find_first_not_of(" \t\r\n");
    if(p==s.npos) return {};
    return s.substr(p,s.find_last_not_of(" \t\r\n")-p+1);
}
bool ready(int fd,short events,Clock::time_point deadline) {
    for (;;) {
        const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-Clock::now()).count();
        if(ms<=0) return false;
        pollfd p{fd,events,0};
        const int n=poll(&p,1,static_cast<int>(ms));
        if(n<0 && errno==EINTR) continue;
        return n>0 && (p.revents&(events|POLLERR|POLLHUP));
    }
}
std::optional<std::string> request(const std::string& path,const std::string& command) {
    sockaddr_un addr{};
    addr.sun_family=AF_UNIX;
    if(path.size()>=sizeof(addr.sun_path)) return {};
    std::memcpy(addr.sun_path,path.c_str(),path.size()+1);
    Fd fd{socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0)};
    if(fd.value<0) return {};
    const auto deadline=Clock::now()+std::chrono::milliseconds(45);
    if(connect(fd.value,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0) {
        if(errno!=EINPROGRESS || !ready(fd.value,POLLOUT,deadline)) return {};
        int err=0; socklen_t len=sizeof(err);
        if(getsockopt(fd.value,SOL_SOCKET,SO_ERROR,&err,&len)<0 || err) return {};
    }
    std::size_t sent=0;
    while(sent<command.size()) {
        if(!ready(fd.value,POLLOUT,deadline)) return {};
        const auto n=send(fd.value,command.data()+sent,command.size()-sent,MSG_NOSIGNAL);
        if(n<0 && (errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK)) continue;
        if(n<=0) return {};
        sent+=static_cast<std::size_t>(n);
    }
    // Hyprland answers a complete request and closes the connection.
    std::string result;
    char buffer[4096];
    while(result.size()<65536) {
        if(!ready(fd.value,POLLIN,deadline)) return {};
        const auto n=recv(fd.value,buffer,sizeof(buffer),0);
        if(n<0 && (errno==EINTR || errno==EAGAIN || errno==EWOULDBLOCK)) continue;
        if(n<0) return {};
        if(n==0) return result;
        result.append(buffer,static_cast<std::size_t>(n));
    }
    return {};
}
std::optional<WindowTarget> parse_window(std::string_view text) {
    const auto first=trim(text.substr(0,text.find('\n')));
    if(!first.starts_with("Window ")) return {};
    auto address=first.substr(7);
    address=address.substr(0,address.find_first_of(" \t"));
    if(address.starts_with("0x")) address.remove_prefix(2);
    if(address.empty() || address.size()>16 ||
       address.find_first_not_of("0123456789abcdefABCDEF")!=address.npos ||
       address.find_first_not_of('0')==address.npos) return {};
    bool floating=false,normal=false;
    int pid=0;
    while(!text.empty()) {
        const auto n=text.find('\n');
        const auto line=trim(text.substr(0,n));
        if(line=="floating: 1") floating=true;
        if(line=="fullscreen: 0") normal=true;
        if(line.starts_with("pid:")) {
            auto value=trim(line.substr(4));
            const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),pid);
            if(error!=std::errc{} || end!=value.data()+value.size()) return {};
        }
        if(n==text.npos) break;
        text.remove_prefix(n+1);
    }
    if(!floating || !normal || pid<=0 || pid==getpid()) return {};
    return WindowTarget{"0x"+std::string(address),pid};
}
class Hyprland final : public WindowBackend {
public:
    explicit Hyprland(std::string path):path_(std::move(path)) {}
    std::optional<WindowTarget> focused_floating() override {
        const auto reply=request(path_,"/activewindow");
        if(!reply) return {};
        return parse_window(*reply);
    }
    bool move(const WindowTarget& target,int dx,int dy) override {
        // Recheck identity, focus and floating status before each update.
        if(focused_floating()!=std::optional<WindowTarget>{target}) return false;
        const auto legacy="/dispatch movewindowpixel "+std::to_string(dx)+" "+std::to_string(dy)+",address:"+target.address;
        const auto lua="/dispatch hl.dsp.window.move({window=\"address:"+target.address+
            "\",x="+std::to_string(dx)+",y="+std::to_string(dy)+",relative=true})";
        const auto first=request(path_,mode_==Mode::legacy?legacy:lua);
        if(!first) return false; // uncertain outcome: never repeat a timed-out move
        if(trim(*first)=="ok") {
            if(mode_==Mode::unknown) mode_=Mode::lua;
            return true;
        }
        if(mode_!=Mode::unknown) return false;
        // Only fall back when the Lua expression was explicitly rejected.
        if(first->find("Invalid dispatcher")==std::string::npos &&
           first->find("invalid dispatcher")==std::string::npos &&
           first->find("Unknown dispatcher")==std::string::npos &&
           first->find("unknown dispatcher")==std::string::npos &&
           first->find("Invalid dispatch")==std::string::npos) {
            std::cerr<<"WGR: Hyprland rejected move: "<<*first<<'\n';
            return false;
        }
        const auto second=request(path_,legacy);
        if(second && trim(*second)=="ok") { mode_=Mode::legacy; return true; }
        return false;
    }
private:
    enum class Mode {unknown,lua,legacy};
    Mode mode_=Mode::unknown;
    std::string path_;
};
}

std::unique_ptr<WindowBackend> make_hyprland_backend() {
    const char* runtime=std::getenv("XDG_RUNTIME_DIR");
    const char* instance=std::getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if(!runtime || !*runtime || !instance || !*instance)
        throw std::runtime_error("Window control currently requires a Hyprland session");
    std::string path=std::string(runtime)+"/hypr/"+instance+"/.socket.sock";
    if(!request(path,"/version"))
        throw std::runtime_error("Cannot contact Hyprland IPC");
    return std::make_unique<Hyprland>(std::move(path));
}
}

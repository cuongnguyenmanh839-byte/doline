#!/usr/bin/env bash

# ==============================================================================
# ESP32-C3 SuperMini Build & Flash Automation Script (Xe Dò Line - code_new)
# ==============================================================================

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CURRENT_TARGET="esp32c3"
DEVICE_NAME="🚗 XE DÒ LINE (ESP32-C3 SuperMini)"
PORT_DEVICE=""

# Mã màu hiển thị Terminal
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
CYAN='\033[0;36m'
MAGENTA='\033[0;35m'
BOLD='\033[1m'
NC='\033[0m' # No Color

ensure_idf_env() {
    if ! command -v idf.py &> /dev/null; then
        echo -e "${YELLOW}[INFO] Đang kích hoạt môi trường ESP-IDF...${NC}"
        if [ -f "$HOME/esp/esp-idf/export.sh" ]; then
            . "$HOME/esp/esp-idf/export.sh" > /dev/null 2>&1
        elif command -v get_idf &> /dev/null; then
            get_idf > /dev/null 2>&1
        else
            echo -e "${RED}[ERROR] Không tìm thấy ~/esp/esp-idf/export.sh! Hãy kiểm tra lại đường dẫn cài đặt ESP-IDF.${NC}"
            exit 1
        fi
    fi
}

get_all_ports() {
    ls /dev/ttyACM* /dev/ttyUSB* 2>/dev/null
}

auto_assign_port() {
    local PORTS=($(get_all_ports))
    if [ ${#PORTS[@]} -ge 1 ]; then
        if [ -z "$PORT_DEVICE" ]; then
            # Ưu tiên ttyACM cho ESP32-C3 SuperMini (giao tiếp trực tiếp qua cổng USB-C / USB Serial JTAG)
            for p in "${PORTS[@]}"; do
                if [[ "$p" == *"ACM"* ]]; then
                    PORT_DEVICE="$p"
                    break
                fi
            done
            [ -z "$PORT_DEVICE" ] && PORT_DEVICE="${PORTS[0]}"
        fi
    fi
}

check_port_validity() {
    if [ -n "$PORT_DEVICE" ] && [ ! -e "$PORT_DEVICE" ]; then
        PORT_DEVICE=""
    fi
    auto_assign_port
}

select_port_menu() {
    local PORTS=($(get_all_ports))
    echo -e "${BLUE}Danh sách các cổng Serial phát hiện trên máy:${NC}"
    if [ ${#PORTS[@]} -eq 0 ]; then
        echo -e "${RED}  (Không tìm thấy thiết bị nào qua cổng /dev/ttyACM* hoặc /dev/ttyUSB*)${NC}"
        PORT_DEVICE=""
        return
    fi

    for i in "${!PORTS[@]}"; do
        echo -e "  [$((i+1))] ${PORTS[$i]}"
    done
    echo -n "Chọn số thứ tự cổng [1-${#PORTS[@]}]: "
    read -r choice
    if [[ "$choice" =~ ^[0-9]+$ ]] && [ "$choice" -ge 1 ] && [ "$choice" -le "${#PORTS[@]}" ]; then
        PORT_DEVICE="${PORTS[$((choice-1))]}"
        echo -e "${GREEN}Đã chọn cổng: $PORT_DEVICE${NC}"
    else
        echo -e "${RED}Lựa chọn không hợp lệ!${NC}"
    fi
}

build_project() {
    ensure_idf_env
    cd "$PROJECT_DIR" || exit 1
    echo -e "${BLUE}======================================================${NC}"
    echo -e "${BOLD}${CYAN}🔨 [BUILD] Đang biên dịch firmware ESP32-C3...${NC}"
    echo -e "${BLUE}======================================================${NC}"
    idf.py build
}

release_port_if_busy() {
    if [ -n "$PORT_DEVICE" ]; then
        local BUSY_PIDS=$(fuser "$PORT_DEVICE" 2>/dev/null)
        if [ -n "$BUSY_PIDS" ]; then
            echo -e "${YELLOW}⚠️  Phát hiện cổng $PORT_DEVICE đang bị tiến trình khác chiếm dụng (PID: $BUSY_PIDS, ví dụ Serial Monitor Arduino IDE).${NC}"
            echo -e "${CYAN}🔄 Đang tự động giải phóng cổng $PORT_DEVICE để nạp/mở log...${NC}"
            fuser -k "$PORT_DEVICE" 2>/dev/null || true
            sleep 0.8
        fi
    fi
}

flash_project() {
    ensure_idf_env
    check_port_validity
    if [ -z "$PORT_DEVICE" ]; then
        echo -e "${RED}[ERROR] Không tìm thấy cổng nạp! Hãy cắm cáp Type-C kết nối ESP32-C3 SuperMini.${NC}"
        select_port_menu
        [ -z "$PORT_DEVICE" ] && return 1
    fi

    release_port_if_busy
    cd "$PROJECT_DIR" || exit 1
    echo -e "${BLUE}======================================================${NC}"
    echo -e "${BOLD}${YELLOW}⚡ [FLASH] Đang nạp firmware vào cổng: $PORT_DEVICE...${NC}"
    echo -e "${BLUE}======================================================${NC}"
    idf.py -p "$PORT_DEVICE" flash
}

monitor_project() {
    ensure_idf_env
    check_port_validity
    if [ -z "$PORT_DEVICE" ]; then
        echo -e "${RED}[ERROR] Không tìm thấy cổng Serial để mở Monitor!${NC}"
        select_port_menu
        [ -z "$PORT_DEVICE" ] && return 1
    fi

    release_port_if_busy
    cd "$PROJECT_DIR" || exit 1
    echo -e "${BLUE}======================================================${NC}"
    echo -e "${BOLD}${MAGENTA}📺 [MONITOR] Mở Serial Monitor trên: $PORT_DEVICE (Bấm Ctrl+] để thoát)${NC}"
    echo -e "${BLUE}======================================================${NC}"
    idf.py -p "$PORT_DEVICE" monitor
}

flash_and_monitor() {
    ensure_idf_env
    check_port_validity
    if [ -z "$PORT_DEVICE" ]; then
        echo -e "${RED}[ERROR] Không tìm thấy cổng nạp! Hãy kết nối ESP32-C3 SuperMini.${NC}"
        select_port_menu
        [ -z "$PORT_DEVICE" ] && return 1
    fi

    release_port_if_busy
    cd "$PROJECT_DIR" || exit 1
    echo -e "${BLUE}======================================================${NC}"
    echo -e "${BOLD}${GREEN}🚀 [FLASH & MONITOR] Nạp firmware và mở log trực tiếp trên: $PORT_DEVICE...${NC}"
    echo -e "${BLUE}======================================================${NC}"
    idf.py -p "$PORT_DEVICE" flash monitor
}

clean_project() {
    ensure_idf_env
    cd "$PROJECT_DIR" || exit 1
    echo -e "${YELLOW}🧹 Đang dọn dẹp thư mục build...${NC}"
    idf.py fullclean
    echo -e "${GREEN}Dọn dẹp hoàn tất!${NC}"
}

menuconfig_project() {
    ensure_idf_env
    cd "$PROJECT_DIR" || exit 1
    idf.py menuconfig
}

set_target_c3() {
    ensure_idf_env
    cd "$PROJECT_DIR" || exit 1
    echo -e "${CYAN}🎯 Đang thiết lập target esp32c3...${NC}"
    idf.py set-target esp32c3
}

erase_flash() {
    ensure_idf_env
    check_port_validity
    if [ -z "$PORT_DEVICE" ]; then
        select_port_menu
        [ -z "$PORT_DEVICE" ] && return 1
    fi
    echo -e "${RED}⚠️  CẢNH BÁO: Đang xóa sạch toàn bộ bộ nhớ Flash trên $PORT_DEVICE...${NC}"
    idf.py -p "$PORT_DEVICE" erase-flash
}

# --- Xử lý tham số truyền vào từ dòng lệnh CLI ---
case "$1" in
    build|b)
        build_project; exit $?
        ;;
    flash|f)
        flash_project; exit $?
        ;;
    monitor|m)
        monitor_project; exit $?
        ;;
    flash-monitor|fm)
        flash_and_monitor; exit $?
        ;;
    clean|c)
        clean_project; exit $?
        ;;
    menuconfig|menu)
        menuconfig_project; exit $?
        ;;
    target)
        set_target_c3; exit $?
        ;;
    erase)
        erase_flash; exit $?
        ;;
    help|-h|--help)
        echo "Cách sử dụng: ./esp.sh [LỆNH]"
        echo "  build         Biên dịch firmware (hoặc: b)"
        echo "  flash         Nạp firmware vào ESP32-C3 (hoặc: f)"
        echo "  monitor       Mở Serial Monitor xem log (hoặc: m)"
        echo "  flash-monitor Nạp code và tự động bật log ngay (hoặc: fm)"
        echo "  clean         Xóa sạch thư mục build (hoặc: c)"
        echo "  menuconfig    Mở menu cấu hình ESP-IDF"
        echo "  target        Đặt lại target esp32c3"
        echo "  erase         Xóa trắng toàn bộ Flash"
        echo "Không truyền tham số: Hiển thị bảng điều khiển trực quan tương tác"
        exit 0
        ;;
    "")
        # Không có tham số -> Chạy menu tương tác bên dưới
        ;;
    *)
        echo -e "${RED}Lệnh không hợp lệ: $1${NC}"
        echo "Dùng './esp.sh help' để xem hướng dẫn sử dụng."
        exit 1
        ;;
esac

# --- BẢNG ĐIỀU KHIỂN TƯƠNG TÁC (INTERACTIVE MENU) ---
while true; do
    check_port_validity
    clear
    echo -e "${CYAN}================================================================${NC}"
    echo -e "${BOLD}${MAGENTA}       ESP32-C3 SUPERMINI TOOLKIT (XE DÒ LINE - IDF SDK)        ${NC}"
    echo -e "${CYAN}================================================================${NC}"
    echo -e "Thiết bị        : ${BOLD}${GREEN}$DEVICE_NAME${NC}"
    echo -e "Chip Target     : ${BOLD}${YELLOW}$CURRENT_TARGET${NC}"
    echo -e "Cổng nạp tự nhận: ${BOLD}${CYAN}${PORT_DEVICE:-"(Chưa phát hiện thiết bị cắm vào)"}${NC}"
    echo -e "Đường dẫn dự án : ${BLUE}$PROJECT_DIR${NC}"
    echo -e "${CYAN}----------------------------------------------------------------${NC}"
    echo -e " [1] 🔨 Build Firmware       (idf.py build)"
    echo -e " [2] ⚡ Flash Firmware       (idf.py flash)"
    echo -e " [3] 📺 Monitor Serial       (idf.py monitor - Bấm Ctrl+] để thoát)"
    echo -e " [4] 🚀 Flash & Monitor      (Nạp code xong tự động bật log xem ngay)"
    echo -e " [5] 🔌 Đổi / Chọn cổng COM  (Tự quét /dev/ttyACM* và /dev/ttyUSB*)"
    echo -e " [6] 🧹 Clean Build          (Xóa cache build: idf.py fullclean)"
    echo -e " [7] ⚙️  Menuconfig           (idf.py menuconfig)"
    echo -e " [8] 🎯 Set Target esp32c3   (Khởi tạo target ban đầu)"
    echo -e " [9] 🗑️  Erase Flash          (Xóa sạch toàn bộ bộ nhớ flash)"
    echo -e " [0] 🚪 Thoát"
    echo -e "${CYAN}================================================================${NC}"
    echo -n "Nhập lựa chọn của bạn [0-9]: "
    read -r opt

    case $opt in
        1) build_project; read -p "Bấm Enter để tiếp tục..." ;;
        2) flash_project; read -p "Bấm Enter để tiếp tục..." ;;
        3) monitor_project; read -p "Bấm Enter để tiếp tục..." ;;
        4) flash_and_monitor; read -p "Bấm Enter để tiếp tục..." ;;
        5) select_port_menu; read -p "Bấm Enter để tiếp tục..." ;;
        6) clean_project; read -p "Bấm Enter để tiếp tục..." ;;
        7) menuconfig_project; read -p "Bấm Enter để tiếp tục..." ;;
        8) set_target_c3; read -p "Bấm Enter để tiếp tục..." ;;
        9) erase_flash; read -p "Bấm Enter để tiếp tục..." ;;
        0) echo -e "${GREEN}Tạm biệt!${NC}"; exit 0 ;;
        *) echo -e "${RED}Lựa chọn không hợp lệ!${NC}"; sleep 1 ;;
    esac
done

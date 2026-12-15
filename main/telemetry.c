#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include "driver/uart.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "control.h"

#define RADIO UART_NUM_2
static bool remote;
static adc_oneshot_unit_handle_t adc;
static int dry = -1, wet = -1;
static int64_t ms(void) { return esp_timer_get_time()/1000; }

static void command(const char *s)
{
    uart_write_bytes(RADIO, s, strlen(s));
    uart_write_bytes(RADIO, "\r\n", 2);
}

// Keep partial lines across polling cycles. Discard oversized frames through EOL.
static bool line(char *out)
{
    static char buf[320];
    static size_t n;
    unsigned char c;
    while (uart_read_bytes(RADIO, &c, 1, pdMS_TO_TICKS(10)) == 1) {
        if (c == '\r' || c == '\n') {
            size_t len = n;
            n = 0;
            if (len && len < sizeof buf) {
                memcpy(out, buf, len);
                out[len] = 0;
                return true;
            }
        } else if (n < sizeof buf) buf[n++] = c;
    }
    return false;
}

static void receive(char *buf, bool enabled);
static int64_t last_rx;

static bool expect(const char *cmd, const char *reply)
{
    char buf[320];
    command(cmd);
    int64_t end = ms()+1500;
    while (ms() < end) {
        if (!line(buf)) continue;
        if (!strncmp(buf,"+RCV=",5)) {
            receive(buf,false);
            continue;
        }
        printf("%s -> %s\n",cmd,buf);
        if (!strcmp(buf,reply)) return true;
        if (strchr(cmd,'?') && strchr(reply,'=') &&
            !strncmp(buf,reply,strcspn(reply,"=")+1)) return false;
        if (!strncmp(buf,"+ERR",4)) break;
    }
    return false;
}

static bool configure(void)
{
    if (!expect("AT","+OK") && !expect("AT","+OK") && !expect("AT","+OK")) return false;
    puts("UART OK");
    const char *settings[] = {remote?"ADDRESS=2":"ADDRESS=1", "NETWORKID=15",
                              "BAND=923000000", "PARAMETER=7,9,1,12", "CRFOP=0", "MODE=0"};
    for (int i=0;i<6;i++) {
        char query[64], reply[64], set[64];
        const char *s=settings[i];
        snprintf(query,sizeof query,"AT+%.*s?",(int)strcspn(s,"="),s);
        snprintf(reply,sizeof reply,"+%s",s);
        snprintf(set,sizeof set,"AT+%s",s);
        if (!expect(query,reply) && (!expect(set,"+OK") || !expect(query,reply))) return false;
    }
    return true;
}

static void send_packet(const char *payload)
{
    char cmd[160];
    snprintf(cmd,sizeof cmd,"AT+SEND=%d,%u,%s",remote?1:2,(unsigned)strlen(payload),payload);
    command(cmd);
}

static int sample(void)
{
    int sum=0, raw;
    for (int i=0;i<32;i++) {
        if (adc_oneshot_read(adc,ADC_CHANNEL_6,&raw)!=ESP_OK) return -1;
        sum+=raw;
        vTaskDelay(1);
    }
    return (sum+16)/32;
}

static void measure(unsigned boot, unsigned seq, bool transmit, bool reply)
{
    int raw=sample(), pct=-1;
    const char *status=raw<0?"ADC_ERROR":raw==0||raw==4095?"SAT":"UNCAL";
    if (raw>=0 && dry>=0 && wet>=0 && dry!=wet) {
        pct=(raw-dry)*100/(wet-dry);
        if (pct<0) pct=0;
        if (pct>100) pct=100;
        if (raw>0 && raw<4095) status="OK";
    }
    char data[100];
    snprintf(data,sizeof data,"T1;2;%08x;%u;%u;%d;%d;%s",boot,seq,(unsigned)(ms()/1000),raw,pct,status);
    printf("LOCAL %s\n",data);
    if (reply) {
        char result[32];
        snprintf(result,sizeof result,"ADC=%d PCT=%d",raw,pct);
        control_reply(result);
    }
    if (transmit) send_packet(data);
}

static void receive(char *buf, bool enabled)
{
    static unsigned previous_boot, last, lost;
    int src,len,rssi,snr,n=0;
    char data[101];
    if (sscanf(buf,"+RCV=%d,%d,%100[^,],%d,%d%n",&src,&len,data,&rssi,&snr,&n)!=5 ||
        buf[n] || src!=(remote?1:2) || len!=(int)strlen(data)) {
        printf("RADIO INVALID %s\n",buf);
        return;
    }
    if (!remote) {
        last_rx=ms();
    }
    printf("RX %s RSSI=%d SNR=%d\n",data,rssi,snr);
    unsigned id,seq,seconds;
    int raw,pct;
    char state[12];
    n=0;
    if (remote && enabled && sscanf(data,"PING;%u%n",&id,&n)==1 && !data[n]) {
        char pong[32];
        snprintf(pong,sizeof pong,"PONG;%u",id);
        send_packet(pong);
    } else if (!remote && sscanf(data,"T1;2;%8x;%u;%u;%d;%d;%11[A-Z_]%n",
               &id,&seq,&seconds,&raw,&pct,state,&n)==6 && !data[n]) {
        if (previous_boot!=id) { last=lost=0; previous_boot=id; }
        if (last && seq<=last) return;
        if (last) lost+=seq-last-1;
        last=seq;
        printf("NODE=2 SEQ=%u UP=%u ADC=%d PCT=%d STATUS=%s RSSI=%d SNR=%d LOST=%u\n",
               seq,seconds,raw,pct,state,rssi,snr,lost);
    }
}

void app_main(void)
{
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_efuse_mac_get_default(mac));
    remote=!memcmp(mac,"\x78\x21\x84\x9d\x9b\x68",6);
    if (!remote && memcmp(mac,"\x78\x21\x84\x9d\xa8\x88",6)) { puts("UNKNOWN MAC"); return; }
    puts(remote?"ROLE REMOTE":"ROLE BASE");
    uart_config_t cfg={.baud_rate=115200,.data_bits=UART_DATA_8_BITS,.parity=UART_PARITY_DISABLE,
        .stop_bits=UART_STOP_BITS_1,.flow_ctrl=UART_HW_FLOWCTRL_DISABLE,.source_clk=UART_SCLK_DEFAULT};
    ESP_ERROR_CHECK(uart_driver_install(RADIO,2048,0,0,NULL,0));
    ESP_ERROR_CHECK(uart_param_config(RADIO,&cfg));
    ESP_ERROR_CHECK(uart_set_pin(RADIO,17,16,UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE));
    if (remote) {
        adc_oneshot_unit_init_cfg_t unit={.unit_id=ADC_UNIT_1};
        adc_oneshot_chan_cfg_t ch={.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_12};
        ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit,&adc));
        ESP_ERROR_CHECK(adc_oneshot_config_channel(adc,ADC_CHANNEL_6,&ch));
        control_init();
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
    bool ready=configure(), enabled=remote && ready, testing=false;
    puts(ready?"READY":"CONFIG ERROR");
    unsigned boot=esp_random(),seq=0;
    int64_t next=0;
    char buf[320],input[64],c;
    size_t used=0;
    unsigned interval=5;
    int64_t check_rx=ms()+35000;
    int64_t retry_ms=60000;
    int64_t probe_at=ms()+12000;
    int64_t observed_rx=0;
    while (true) {
        char cmd[64],result[32];
        if (remote && control_poll(cmd)) {
            int a,b,n=0;
            if (!strcmp(cmd,"STATUS")) {
                snprintf(result,sizeof result,"%s %us %s",!ready?"ERROR":testing?"TEST":enabled?"ON":"OFF",
                         interval,dry<0?"UNCAL":"CAL");
                control_reply(result);
            } else if (!strcmp(cmd,"READ")) {
                measure(boot,seq,false,true);
            } else if (!strcmp(cmd,"START")) {
                if (ready) { enabled=true; testing=false; next=0; }
                control_reply(ready?"STARTED":"RADIO ERROR");
            } else if (!strcmp(cmd,"STOP")) {
                enabled=testing=false;
                control_reply("STOPPED");
            } else if (sscanf(cmd,"INTERVAL %4d%n",&a,&n)==1 && !cmd[n] && a>=5 && a<=3600) {
                interval=a;
                next=ms()+interval*1000;
                snprintf(result,sizeof result,"INTERVAL %us",interval);
                control_reply(result);
            } else if (sscanf(cmd,"CAL %4d %4d%n",&a,&b,&n)==2 && !cmd[n] &&
                       a>=0 && a<=4095 && b>=0 && b<=4095 && a!=b) {
                dry=a; wet=b;
                control_reply("CAL OK");
            } else control_reply("INVALID COMMAND");
        }
        while (read(STDIN_FILENO,&c,1)==1) {
            if (c!='\r' && c!='\n') {
                if (used<sizeof input-1) input[used++]=c;
                continue;
            }
            input[used]=0;
            used=0;
            unsigned id;
            int a,b;
            if (!strcmp(input,"STATUS")) printf("%s %s\n",ready?"READY":"CONFIG ERROR",remote?"REMOTE":"BASE");
            else if (!remote && !strcmp(input,"CHECK")) ready=configure();
            else if (!remote && !strcmp(input,"RESET RADIO")) check_rx=0;
            else if (ready && !strcmp(input,"START")) { enabled=true; testing=false; next=0; puts("STARTED"); }
            else if (ready && !strcmp(input,"TEST")) { enabled=false; testing=true; puts("STARTED"); }
            else if (!strcmp(input,"STOP")) { enabled=testing=false; puts("STOPPED"); }
            else if (ready && !remote && sscanf(input,"PING %u",&id)==1) {
                char ping[32];
                snprintf(ping,sizeof ping,"PING;%u",id);
                send_packet(ping);
            } else if (remote && sscanf(input,"CAL %d %d",&a,&b)==2 &&
                       a>=0 && a<=4095 && b>=0 && b<=4095 && a!=b) {
                dry=a; wet=b; puts("CAL OK");
            }
        }
        if (line(buf)) {
            if (!strcmp(buf,"+READY") || !strcmp(buf,"+RESET")) {
                puts("RADIO RESET");
                vTaskDelay(pdMS_TO_TICKS(500));
                ready=configure();
                if (!ready) enabled=testing=false;
                puts(ready?"RADIO RESTORED":"CONFIG ERROR");
            } else if (!strncmp(buf,"+RCV=",5)) {
                receive(buf,enabled || testing);
            } else if (!remote && !strcmp(buf,"+ERR=17")) {
                puts("RADIO +ERR=17");
                check_rx=0;
            }
            else printf("RADIO %s\n",buf);
        }
        if (!remote && last_rx!=observed_rx) {
            observed_rx=last_rx;
            check_rx=last_rx+35000;
            probe_at=last_rx+12000;
            retry_ms=60000;
        }
        // Reapply modulation once after a gap, even if the query still looks correct.
        if (!remote && ms()>=probe_at && ms()<check_rx) {
            probe_at=check_rx;
            ready=configure();
            if (ready && last_rx==observed_rx) {
                puts("RADIO RX REFRESH");
                ready=expect("AT+PARAMETER=7,9,1,12","+OK");
            }
        }
        // The MCU can still answer STATUS when the radio has stopped receiving.
        // Back off if the remote is offline or reporting at a longer interval.
        if (!remote && ms()>=check_rx) {
            puts("RADIO RESET AT");
            command("AT+RESET");
            int64_t until=ms()+1600;
            while (ms()<until) {
                if (!line(buf)) continue;
                if (!strcmp(buf,"+READY")) break;
                if (!strncmp(buf,"+RCV=",5)) receive(buf,false);
            }
            ready=configure();
            puts(ready?"RADIO RESTORED":"CONFIG ERROR");
            check_rx=ms()+retry_ms;
            probe_at=ms()+retry_ms/2;
            if (retry_ms<480000) retry_ms*=2;
        }
        if (remote && !testing && ms()>=next) {
            next=ms()+interval*1000;
            if (enabled) seq++;
            measure(boot,seq,enabled,false);
        }
    }
}

// Same storage implementation as the board, with a fake NVS driver.
#include "../firmware/wifi_store.h"
#include "../panel.h"
#include "nvs_flash.h"
#include "esp_partition.h"
#include <assert.h>
#include <stdio.h>
static Profile old = {"legacy", "abcdefgh"}, saved, pending;
static int writes, legacy_reads;
static bool dedicated, broken, full;

const void *esp_partition_find_first(int type, int subtype, const char *name) {
    assert(type==ESP_PARTITION_TYPE_DATA && subtype==ESP_PARTITION_SUBTYPE_DATA_NVS && !strcmp(name,"bridge_cfg"));
    return dedicated ? &saved : NULL;
}
esp_err_t nvs_flash_init(void) { assert(!dedicated); return broken ? TEST_ERROR : ESP_OK; }
esp_err_t nvs_flash_init_partition(const char *name) {
    assert(dedicated && !strcmp(name,"bridge_cfg"));
    return broken ? TEST_ERROR : ESP_OK;
}
esp_err_t nvs_open_from_partition(const char *part, const char *ns, int mode, nvs_handle_t *handle) {
    assert(!strcmp(part,dedicated?"bridge_cfg":"nvs"));
    if (!strcmp(ns,"desk_wifi")) {
        assert(!dedicated && mode==NVS_READONLY);
        ++legacy_reads;
        *handle=2;
        return ESP_OK;
    }
    assert(!strcmp(ns,"agora_bridge"));
    *handle=1;
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *out, size_t *size) {
    assert(!strcmp(key,"profile") && *size==sizeof(Profile));
    Profile *p=handle==2 ? &old : &saved;
    if (!p->ssid[0]) return ESP_ERR_NVS_NOT_FOUND;
    memcpy(out,p,sizeof(*p));
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t handle,const char *key,const void *in,size_t size) {
    assert(handle==1 && !strcmp(key,"profile") && size==sizeof(Profile));
    if (full) return TEST_ERROR;
    memcpy(&pending,in,size);
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t handle) {
    assert(handle==1);
    ++writes;
    saved=pending;
    return ESP_OK;
}
void nvs_close(nvs_handle_t handle) { assert(handle==1 || handle==2); }

int main(void) {
    Profile a={"Home","passcode1"}, b={"Office","passcode2"}, out;
    assert(wifi_store_init());
#ifdef BRIDGE_LEGACY_WIFI
    assert(wifi_store_load(&out) && !strcmp(out.ssid,"legacy") && legacy_reads==1);
#else
    assert(!wifi_store_load(&out) && !legacy_reads);
#endif
    for(int d=0;d<2;d++) {
        dedicated=d;
        saved=(Profile){0};
        writes=0;
        assert(wifi_store_init());
        assert(!wifi_store_commit(&a,true,false) && !writes);
        assert(wifi_store_commit(&a,true,true) && writes==1);
        assert(wifi_store_init() && wifi_store_load(&out) && !memcmp(&out,&a,sizeof(a)));
        assert(!wifi_store_commit(&b,false,true) && !wifi_store_commit(&b,true,false));
        full=true;
        assert(!wifi_store_commit(&b,true,true));
        full=false;
        assert(wifi_store_load(&out) && !memcmp(&out,&a,sizeof(a)) && writes==1);
        assert(wifi_store_commit(&b,true,true) && writes==2);
        assert(wifi_store_init() && wifi_store_load(&out) && !memcmp(&out,&b,sizeof(b)));
        broken=true;
        assert(!wifi_store_init() && !wifi_store_commit(&a,true,true));
        broken=false;
        assert(wifi_store_init() && wifi_store_load(&out) && !strcmp(out.ssid,"Office"));
        saved.ssid[32]='x';
        assert(!wifi_store_load(&out));
    }
    assert(!strcmp(old.ssid,"legacy"));
    puts("PASS " BOARD_NAME " persistence, change, failed join, one-shot, storage failures, legacy isolation");
}

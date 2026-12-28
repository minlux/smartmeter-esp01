/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <memory> //unique_ptr
#include "esp_system.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "app_version.h"
#include "mbedtls/bignum.h"
#include "mbedtls/sha256.h"
#include "ota_key.h"
#include "ota.h"


/* -- Defines ------------------------------------------------------------- */

//firmware image layout: image | signature | signature length (uint32 LE); see sign_firmware.py
#define OTA_SIGNATURE_LEN  sizeof(ota_key_n)



/* -- Types --------------------------------------------------------------- */

/* -- (Module) Global Variables ------------------------------------------- */
static const char * const TAG = "OTA"; //log tag

static struct
{
    long id; //connection id
    unsigned int cnt;
    const esp_partition_t * partition;
    esp_ota_handle_t otaHandle;
} firmwareUpdate;




/* -- Module Global Function Prototypes ----------------------------------- */
static bool verify_firmware(const esp_partition_t * partition, uint32_t size);


/* -- Implementation ------------------------------------------------------ */

//check the RSA signature (SHA256, PKCS#1 v1.5) of the image written to the partition.
//uses the bignum and sha256 functions of mbedtls only, which are linked anyway (wpa_supplicant)
//on failure, the image is erased, so it can't be booted
static bool verify_firmware(const esp_partition_t * partition, uint32_t size)
{
    //ASN.1 header in front of the hash (PKCS#1 v1.5)
    static const uint8_t digestInfo[] = { 0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01,
        0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20 };
    constexpr unsigned int T = sizeof(digestInfo) + 32; //length of digestInfo + hash

    std::unique_ptr<uint8_t[]> buf(new uint8_t[OTA_SIGNATURE_LEN]);
    uint8_t hash[32];
    uint32_t len = 0;
    bool ok = false;

    //trailer: signature length
    if (size >= (OTA_SIGNATURE_LEN + sizeof(len)))
    {
        size -= sizeof(len);
        esp_partition_read(partition, size, &len, sizeof(len));
        size -= OTA_SIGNATURE_LEN; //size of the image without signature
    }
    if (len == OTA_SIGNATURE_LEN)
    {
        //hash the image
        mbedtls_sha256_context sha;
        mbedtls_sha256_init(&sha);
        mbedtls_sha256_starts_ret(&sha, 0);
        for (uint32_t pos = 0; pos < size; pos += OTA_SIGNATURE_LEN)
        {
            const uint32_t n = ((size - pos) < OTA_SIGNATURE_LEN) ? (size - pos) : OTA_SIGNATURE_LEN;
            esp_partition_read(partition, pos, buf.get(), n);
            mbedtls_sha256_update_ret(&sha, buf.get(), n);
        }
        mbedtls_sha256_finish_ret(&sha, hash);
        mbedtls_sha256_free(&sha);

        //em = signature ^ e mod n
        esp_partition_read(partition, size, buf.get(), OTA_SIGNATURE_LEN);
        mbedtls_mpi s, e, n, em;
        mbedtls_mpi_init(&s);
        mbedtls_mpi_init(&e);
        mbedtls_mpi_init(&n);
        mbedtls_mpi_init(&em);
        ok = (mbedtls_mpi_read_binary(&s, buf.get(), OTA_SIGNATURE_LEN) == 0) &&
             (mbedtls_mpi_read_binary(&n, ota_key_n, sizeof(ota_key_n)) == 0) &&
             (mbedtls_mpi_lset(&e, OTA_KEY_E) == 0) &&
             (mbedtls_mpi_exp_mod(&em, &s, &e, &n, nullptr) == 0) &&
             (mbedtls_mpi_write_binary(&em, buf.get(), OTA_SIGNATURE_LEN) == 0);
        mbedtls_mpi_free(&s);
        mbedtls_mpi_free(&e);
        mbedtls_mpi_free(&n);
        mbedtls_mpi_free(&em);

        //em must be: 00 01 FF..FF 00 digestInfo hash
        const uint8_t * const p = buf.get();
        ok = ok && (p[0] == 0x00) && (p[1] == 0x01) && (p[OTA_SIGNATURE_LEN - T - 1] == 0x00) &&
             (memcmp(&p[OTA_SIGNATURE_LEN - T], digestInfo, sizeof(digestInfo)) == 0) &&
             (memcmp(&p[OTA_SIGNATURE_LEN - 32], hash, 32) == 0);
        for (unsigned int i = 2; i < (OTA_SIGNATURE_LEN - T - 1); ++i)
        {
            ok = ok && (p[i] == 0xff);
        }
    }

    ESP_LOGI(TAG, "Signature %s; stack free=%u", ok ? "valid" : "INVALID", (unsigned)uxTaskGetStackHighWaterMark(NULL));
    if (!ok)
    {
        esp_partition_erase_range(partition, 0, SPI_FLASH_SEC_SIZE); //make the image unbootable
    }
    return ok;
}


// HTTP PUT /firmware
//Body: signed firmware image (build/smartmeter.signed.bin, see sign_firmware.py)
//Response: 200, text/plain
//Response: 403, text/plain - invalid signature
//Response: 5xx - flash error
//
// curl -i -X PUT --data-binary @smartmeter.signed.bin http://192.168.178.38/firmware
void ota_put_firmware(void * _arg, Mongoose::HttpServer::Request * request,
    Mongoose::HttpServer::Response * response, const Mongoose::HttpServer::Route * route)
{
    //check for begin of new request
    if (response->id != firmwareUpdate.id)
    {
        firmwareUpdate.id = response->id; //that's the new connection id
        firmwareUpdate.cnt = 0; //reset counter on new connection
        firmwareUpdate.partition = esp_ota_get_next_update_partition(NULL);
        ESP_LOGI(TAG, "Writing to partition %s at offset 0x%x",
            firmwareUpdate.partition->label, firmwareUpdate.partition->address);
        esp_err_t err = esp_ota_begin(firmwareUpdate.partition, 0, &firmwareUpdate.otaHandle);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "esp_ota_begin failed; err=%d", err);
            response->reply(500);
            return;
        }
    }

    const unsigned int len = request->chklen();
    firmwareUpdate.cnt += len;
    if (len)
    {
        //programm data
        esp_err_t err = esp_ota_write(firmwareUpdate.otaHandle, request->chunk(), len);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "esp_ota_write failed; err=0x%x", err);
            esp_ota_end(firmwareUpdate.otaHandle);
            response->reply(501);
            return;
        }
    }
    else
    {
        //finalize
        esp_err_t err = esp_ota_end(firmwareUpdate.otaHandle);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "esp_ota_end failed");
            response->reply(502);
            return;
        }
        if (!verify_firmware(firmwareUpdate.partition, firmwareUpdate.cnt))
        {
            response->reply(403, nullptr, "Invalid signature", 17);
            return;
        }
        err = esp_ota_set_boot_partition(firmwareUpdate.partition);
        if (err != ESP_OK)
        {
            ESP_LOGE(TAG, "esp_ota_set_boot_partition failed; err=0x%x", err);
            response->reply(503);
            return;
        }

        //success
        response->replyText("OK, firmware installed successfully.");
    }
}

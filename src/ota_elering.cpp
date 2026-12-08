#include "arska_common.h"

#ifdef PRICE_ELERING_ENABLED
#define ELERING_CC_COUNT 4
struct elering_cc_st
{
  char entsoe_country_code[17]; //!< identifier used in data structures
  char elering_country_code[3];
};

const elering_cc_st elering_ccs[ELERING_CC_COUNT] =
    {{"10Y1001A1001A39I", "ee"},
     {"10YFI-1--------U", "fi"},
     {"10YLV-1001A00074", "lv"},
     {"10YLT-1001A0008Q", "lt"}};

bool get_backup_country_code(const char *entsoe_country_code, char *backup_country_code)
{
  for (int i = 0; i < ELERING_CC_COUNT; i++)
    if (strcmp(elering_ccs[i].entsoe_country_code, entsoe_country_code) == 0)
    {
      strcpy(backup_country_code, elering_ccs[i].elering_country_code);
      return true;
    }
  return false;
}
bool get_entsoe_country_code(const char *backup_country_code, char *entsoe_country_code)
{
  for (int i = 0; i < ELERING_CC_COUNT; i++)
    if (strcmp(elering_ccs[i].elering_country_code, backup_country_code) == 0)
    {
      strcpy(entsoe_country_code, elering_ccs[i].entsoe_country_code);
      return true;
    }
  return false;
}

// handle timeseries pointed by prices_in
bool get_price_data_elering(char *country_code)
{
  Serial.printf("get_price_data_elering \n");

  WiFiClientSecure client_https;
  char url[120];
  Serial.printf("Elering country code: %s\n", country_code);
  time_t history_wanted_min_ts, future_wanted_max_ts; // we do not need prices out of this range

  tm tm_struct;
  String line;
  int sep1, sep2;
  String ts_string, val_string;
  time_t ts;
  float price;
  char query_period_start_str[32];
  char query_period_end_str[32];
  int price_rows = 0;
  time_t ts_min = 4102444800;
  time_t ts_max = 0; // in the future
  time_t ts_min_stored;
  // time_t ts_window_start = -1;
  // long prices_local[MAX_PRICE_PERIODS];
  bool response_is_chunked = false;

  if (!setCACertificate(&client_https, nullptr, elering_ca_filename, "Elering", s.disable_ca_checks))
    return false;

  client_https.setTimeout(15); // was 15 Seconds
  client_https.setHandshakeTimeout(5);

  yield();

  if (!connect_https_with_check(&client_https, host_prices_elering, httpsPort, "Elering"))
    return false;

  yield();

  get_price_query_range(time(nullptr), &history_wanted_min_ts, &future_wanted_max_ts, nullptr, nullptr);

  gmtime_r(&history_wanted_min_ts, &tm_struct);
  snprintf(query_period_start_str, sizeof(query_period_start_str), "%04d-%02d-%02dT%02d%%3A%02d%%3A00Z", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday, tm_struct.tm_hour, tm_struct.tm_min);
  gmtime_r(&future_wanted_max_ts, &tm_struct);
  snprintf(query_period_end_str, sizeof(query_period_end_str), "%04d-%02d-%02dT%02d%%3A%02d%%3A00Z", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday, tm_struct.tm_hour, tm_struct.tm_min);

  Serial.printf("Query period: %s - %s\n", query_period_start_str, query_period_end_str);

  client_https.setTimeout(15); // was 15 Seconds
  delay(1000);

  /// api/nps/price/csv?start=2020-05-31T20%3A59%3A59.999Z&end=2020-06-30T20%3A59%3A59.999Z&fields=fi
  snprintf(url, sizeof(url), "/api/nps/price/csv?start=%s&end=%s&fields=%s", query_period_start_str, query_period_end_str, country_code);

  Serial.printf("Requesting URL: %s\n", url);

  client_https.print(String("GET ") + url + " HTTP/1.0\r\n" +
                     "Host: " + host_prices_elering + "\r\n" +
                     "User-Agent: ArskaNodeESP\r\n" +
                     "Connection: close\r\n\r\n");

  // Serial.println("request sent");
  if (client_https.connected())
    Serial.println("client_https connected");
  else
  {
    Serial.println("client_https not connected");
    return false;
  }
  ChunkReader chunk_reader(client_https, "");
  yield();

  unsigned long task_started = millis();
  while (client_https.connected())
  {
    String lineh = client_https.readStringUntil('\n');
    if (lineh.startsWith("Transfer-Encoding:") && lineh.indexOf("chunked") >= 0)
    {
      response_is_chunked = true;
      // endOfChunks = false; // init static

      Serial.println("Chunked data");
    }

    //  Serial.println(lineh);
    if (lineh == "\r")
    {
      Serial.println("headers received");
      break;
    }
    if (millis() - task_started > 10000)
    {
      Serial.println(PSTR("Timeout in receiving headers"));
      // client_https.stop();
      clean_stop_client(client_https);

      return false;
    }
    yield();
  }

  Serial.println(F("Waiting the document"));
  bool missing_initiated = false;

  delay(1000);
  while (client_https.available())
  {
    // prepare for missing data points, do not initiate before we get some data
    if (!missing_initiated)
    {
      for (int i = 0; i < prices_in->n(); i++)
      {
        prices_in->set_by_pos(i, VARIABLE_LONG_UNKNOWN); // VARIABLE_LONG_MISSING
      }
      missing_initiated = true;
    }

    // #pragma message("REMOVE THIS, simulates failing connection before all prices are received")
    //     Serial.println(" REMOVE THIS, simulates failing connection before all prices are received ");
    //     break;

    if (response_is_chunked)
    {
      //  line = read_http11_line(&client_https);
      // line = read_chunked_line(client_https, "");
      line = chunk_reader.read_line();
      line.trim();
      //   Serial.print(line);
    }
    else
    {
      line = client_https.readStringUntil('\n');
    }

    line.trim();
    line.replace("\"", "");
    sep1 = line.indexOf(";");
    sep2 = line.lastIndexOf(";");
    // Serial.printf("%s  (%d,%d)\n ",line.c_str(),sep1,sep2);
    if (sep1 > -1 && sep2 > -1 && sep2 > sep1)
    {
      ts_string = line.substring(0, sep1);
      ts_string.trim(); // remove?

      val_string = line.substring(sep2 + 1);
      val_string.trim(); // remove?
      val_string.replace(",", ".");
      ts = ts_string.toInt();
      //   if (ts > ACCEPTED_TIMESTAMP_MINIMUM )
      if (ts >= history_wanted_min_ts && ts <= future_wanted_max_ts) // handle only values in range, there should be no extra from Elering anyway
      {
        price = val_string.toFloat();
        // Serial.printf("-> |%s],  |%s| -> ",  ts_string.c_str(), val_string.c_str());
        //    Serial.printf("%lld,  %f\n", (long long)ts, price);
        //   price_idx = price_rows % MAX_PRICE_PERIODS;
        //   prices_local[price_idx] = (long)(price * 100 + 0.5);
        price_rows++;
        (void)ts_min_stored; // Suppress unused variable warning
        ts_min = min(ts_min, ts);
        ts_max = max(ts_max, ts);
#ifdef MTU15M_ENABLED
        ts_min_stored = get_hour_start_ts(ts_max) - MAX_PRICE_PERIODS * PRICE_RESOLUTION_SEC + SECONDS_IN_HOUR;

        SECONDS_IN_HOUR *(int)((ts_max - (MAX_PRICE_PERIODS)*PRICE_RESOLUTION_SEC) / SECONDS_IN_HOUR - 1) + SECONDS_IN_HOUR;

        // ts_min_stored = ts_max - (MAX_PRICE_PERIODS-1) * PRICE_RESOLUTION_SEC;
        if (prices_in->start() != ts_min_stored)
        {
          prices_in->set_store_start(ts_min_stored);
        }

        prices_in->set(ts, (long)(price * 100 + 0.5));

#endif
      }
    }
  } // while

  // client_https.stop();
  clean_stop_client(client_https);

  yield();

  if (price_rows < 47)
  {
    Serial.println(F("Incomplete price data from Elering"));
    return false;
  }

#ifdef MTU15M_ENABLED
  // maybe check for success...
  // prices_in->debug_print();
  prices_in->fill_gaps();
  prices_expires_ts = ts_max - (10 * SECONDS_IN_HOUR); // prices for next day should come after 12hUTC, so no need to query before that
  Serial.printf("prices_expires_ts %lu\n", prices_expires_ts);
  Serial.println(F("Finished succesfully get_price_data_elering."));

  prices_in->apply_pricemodifier(false);
  prices_in->debug_print();

  Serial.printf("MTU15M_ENABLED get_price_data_elering end ok.\n");
  return true;
#endif

  return false;
}
#endif

#ifdef OTA_DOWNLOAD_ENABLED

String update_releases = "{}"; // software releases for updates, cached in RAM
String update_release_selected = "";
time_t release_cache_expires_ts = 0;
/**
 * @brief Get firmware releases from download web server
 *
 * @return true
 * @return false
 */

bool get_releases()
{
  if (release_cache_expires_ts > time(nullptr))
  {
    Serial.println(F("Release cache still valid. No query."));
    return true;
  }

  WiFiClientSecure client_https;

  if (s.disable_ca_checks)
  {
    Serial.println(F("Connecting Arska install site without CA check."));
    client_https.setInsecure();
  }
  else
  {
    setCACertificate(&client_https, letsencrypt_ca_certificate, nullptr, "Firmware", s.disable_ca_checks);
  }
  if (!client_https.connect(RELEASES_HOST, 443))
  {
    Serial.println(F("Cannot get release info from the firmware site."));
    return false;
  }

  client_https.print("GET " RELEASES_URL " HTTP/1.1\r\n"
                     "Host: " RELEASES_HOST "\r\n"
                     "User-Agent: ArskaNoderESP\r\n"
                     "Connection: close\r\n\r\n");

  while (client_https.connected())
  {
    String lineh = client_https.readStringUntil('\n');
    if (lineh == "\r")
    {
      break;
    }
  }

  if (client_https.connected())
  {
    update_releases = client_https.readString();
    Serial.println(update_releases);
    release_cache_expires_ts = time(nullptr) + 2 * SECONDS_IN_HOUR;
  }

  // client_https.stop();
  clean_stop_client(client_https);

  return true;
}
/**
 * @brief // Callback called after succesful flash(program) update
 *
 */
void flash_update_ended()
{
  Serial.println("flash_update_ended:HTTP update process finished");
  // set phase to enable fs version check after next boot
  s.ota_update_phase = OTA_PHASE_FWUPDATED_CHECKFS;
  writeToEEPROM();
  delay(1000);
  todo_in_loop_restart = true;
}

// declare
bool create_shadow_settings();

/**
 * @brief Download and update flash(program), restarts the device if successful
 *
 * @return t_httpUpdate_return
 */

t_httpUpdate_return update_program()
{
  Serial.printf(PSTR("Updating firmware to version %s\n"), update_release_selected.c_str());
  if (String(VERSION_BASE).equals(update_release_selected))
  {
    Serial.println(F("No need for firmware update."));
    return HTTP_UPDATE_NO_UPDATES;
  }
  // create shadow settings file
  create_shadow_settings();

  WiFiClientSecure client_https;
  Serial.println("update_program");

  if (s.disable_ca_checks)
  {
    Serial.println(F("Connecting Arska install site without CA check."));
    client_https.setInsecure();
  }
  else
  {
    setCACertificate(&client_https, letsencrypt_ca_certificate, nullptr, "Firmware", s.disable_ca_checks);
  }

  client_https.setTimeout(15); // timeout for SSL fetch
  String file_to_download = "/arska-install/files/" + String(HWID) + "/" + update_release_selected + "/firmware.bin";
  Serial.println(file_to_download);

  // TODO: maybe not call from web fetch update
  httpUpdate.onEnd(flash_update_ended); // change update phase after succesful update but before restart
  t_httpUpdate_return result = httpUpdate.update(client_https, host_releases, 443, file_to_download);

  return result;
}
/**
 * @brief Callback called after succesfull filesystem update
 *
 */
void fs_update_ended()
{
  Serial.println("CALLBACK:  FS HTTP update process finished");
  // set phase to none/finished
  s.ota_update_phase = OTA_PHASE_NONE;
  writeToEEPROM();
}

/**
 * @brief Download and update littlefs filesystem
 *
 * @return t_httpUpdate_return
 */
t_httpUpdate_return update_fs()
{
  Serial.printf(PSTR("Updating filesystem to version %s\n"), VERSION_BASE); // oli VERSION_BASE
  if (String(VERSION_BASE).equals(version_fs_base))
  {
    Serial.println(F("No need for filesystem update."));
    return HTTP_UPDATE_NO_UPDATES;
  }
  WiFiClient wifi_client;
  FILESYSTEM.end();

  // TODO: update to new version without String when you can test it
  String file_to_download = "http://" + String(host_releases) + "/arska-install/files/" + String(HWID) + "/" + String(VERSION_BASE) + "/" + fs_filename;
  Serial.println(file_to_download);

  httpUpdate.onEnd(fs_update_ended); // change update phase after succesful update but before restart
  t_httpUpdate_return update_ok = httpUpdate.updateSpiffs(wifi_client, file_to_download.c_str(), "");
  if (update_ok == HTTP_UPDATE_FAILED)
  {
    Serial.println(F("Filesystem update failed!"));
    FILESYSTEM.begin(); // remount
    return update_ok;
  }
  if (update_ok == HTTP_UPDATE_OK)
  {
    Serial.println(F("Restarting after filesystem update."));
    log_msg(MSG_TYPE_FATAL, "Restarting after filesystem update.", false);

    ESP.restart(); // Restart to recreate cache files etc
  }
  return update_ok;
}
/**
 * @brief Update flash(program) or filesystem
 *
 * @param cmd
 */
void update_firmware_partition(uint8_t partition_type)
{
  Serial.printf(PSTR("update_firmware_partition cmd %d, ota_update_phase %d"), (int)partition_type, s.ota_update_phase);
  t_httpUpdate_return update_result;
  if (partition_type == U_FLASH)
  {
    now_updating = partition_type;
    update_result = update_program();
  }
  else
  {
    if (s.ota_update_phase == OTA_PHASE_FWUPDATED_CHECKFS || true) // phase check disabled, maybe not always updated
    {
      now_updating = partition_type;
      update_result = update_fs();
    }
    else
    {
      Serial.printf(PSTR("Filesystem update requested but phase %d does not match.\n"), (int)s.ota_update_phase);
      Serial.println(s.ota_update_phase);
      return; // not correct update phase, should not normally end up here
    }
  }
  switch (update_result)
  {
  case HTTP_UPDATE_FAILED:
    Serial.printf("HTTP_UPDATE_FAILED Error (%d): %s\n", httpUpdate.getLastError(), httpUpdate.getLastErrorString().c_str());
    break;

  case HTTP_UPDATE_NO_UPDATES:
    Serial.println("HTTP_UPDATE_NO_UPDATES");
    break;

  case HTTP_UPDATE_OK:
    Serial.println("HTTP_UPDATE_OK");
    break;
  }
  now_updating = 255; // update finished
}

// The other html pages come from littlefs filesystem, but on update we do not want to be dependant on that

// minified from/data/update.html with https://www.textfixer.com/html/compress-html-compression.php
//  no double quotes, no onload etc with strinb params, no double slash // comments

// only manual update, automatic is integrated
// const char update_page_html[] PROGMEM = "<html><head> <!-- Copyright Netgalleria Oy 2023, Olli Rinne, Unminimized version: /data/update.html --> <title>Arska update</title> <script src='https://cdnjs.cloudflare.com/ajax/libs/jquery/3.6.0/jquery.min.js'></script> <style> body { background-color: #fff; margin: 1.8em; font-size: 20px; font-family: lato, sans-serif; color: #485156; } .indent { margin-left: 2em; clear: left; } a { cursor: pointer; border-bottom: 3px dotted #485156; color: black; text-decoration: none; } </style></head><body> <script> window.addEventListener('load', (event) => { init_document(); }); let hw = ''; let load_count = 0; let VERSION_SHORT = ''; function init_document() { if (window.jQuery) { /* document.getElementById('frm2').addEventListener('submit', (event) => { return confirm('Update software, this can take several minutes.'); });*/ $.ajax({ url: '/application', dataType: 'json', async: false, success: function (data, textStatus, jqXHR) { VERSION_SHORT = data.VERSION_SHORT; $('#ver_sw').text(data.VERSION); $('#ver_fs').text(data.version_fs); }, error: function (jqXHR, textStatus, errorThrown) { console.log('Cannot get /application', textStatus, jqXHR.status); } }); } else { console.log('Cannot load jQuery library'); } } function _(el) { return document.getElementById(el); } function upload() { var file = _('firmware').files[0]; var formdata = new FormData(); formdata.append('firmware', file); var ajax = new XMLHttpRequest(); ajax.upload.addEventListener('progress', progressHandler, false); ajax.addEventListener('load', completeHandler, false); ajax.addEventListener('error', errorHandler, false); ajax.addEventListener('abort', abortHandler, false); ajax.open('POST', 'doUpdate'); ajax.send(formdata); } function progressHandler(event) { _('loadedtotal').innerHTML = 'Uploaded ' + event.loaded + ' bytes of ' + event.total; var percent = (event.loaded / event.total) * 100; _('progressBar').value = Math.round(percent); _('status').innerHTML = Math.round(percent) + '&percnt; uploaded... please wait'; } function reloadAdmin() { window.location.href = '/update'; } function completeHandler(event) { _('status').innerHTML = event.target.responseText; _('progressBar').value = 0; setTimeout(reloadAdmin, 20000); } function errorHandler(event) { _('status').innerHTML = 'Upload Failed'; } function abortHandler(event) { _('status').innerHTML = 'Upload Aborted'; } </script> <h1>Arska firmware and filesystem update</h1> <div class='indent'> <p><a href='/settings?format=file'>Backup configuration</a> before starting upgrade.</p><br> </div> <div id='div_upd1'> <h3>Upload firmware files</h3> <div class='indent'> <p>Download files from <a href='https://iot.netgalleria.fi/arska-install/'>the installation page</a> or build from <a href='https://github.com/Netgalleria/arska-node'>the source code</a>. Update software (firmware.bin) first and filesystem (littlefs.bin) after that. After update check version data from the bottom of the page - update could be succeeded even if you get an error message. </p> <form id='frm1' method='post' enctype='multipart/form-data'> <input type='file' name='firmware' id='firmware' onchange='upload()'><br> <progress id='progressBar' value='0' max='100' style='width:250px;'></progress> <h2 id='status'></h2> <p id='loadedtotal'></p> </form> </div> </div> Current versions:<br> <table><tr><td>Firmware:</td><td><span id='ver_sw'>*</span></td></tr><tr><td>Filesystem:</td><td><span id='ver_fs'>*</span></td></tr></table> <br><a href='/'>Return to Arska</a></body></html>";
const char update_page_html[] PROGMEM = "<html><head><!-- Copyright Netgalleria Oy 2023, Olli Rinne, Unminimized version: /data/update.html --><title>Arska update</title><script src='https://cdnjs.cloudflare.com/ajax/libs/jquery/3.6.0/jquery.min.js'></script><style>body {background-color: #fff;margin: 1.8em;font-size: 20px;font-family: lato, sans-serif;color: #485156;}.indent {margin-left: 2em;clear: left;}a {cursor: pointer;border-bottom: 3px dotted #485156;color: black;text-decoration: none;}</style></head><body><script>window.addEventListener('load', (event) => {update_status();});function update_status() {if (window.jQuery) {$.ajax({url: '/application',dataType: 'json',async: false,success: function (data, textStatus, jqXHR) {var now_updating = 255;   $('#ver_sw').text(data.VERSION); if (data.now_updating == 0) {$('#ver_sw').append(', <b>now updating!</b>');} $('#ver_fs').text(data.version_fs); console.log('now_updating',data.now_updating); if (data.now_updating == 100) {$('#ver_fs').append(', <b>now updating!</b>');} if (data.now_updating==255) { $('#frm1').show(1000); } else { $('#frm1').hide(1000); setTimeout(function () { update_status(); }, 5000); }},error: function (jqXHR, textStatus, errorThrown) {console.log('Cannot get /application', textStatus, jqXHR.status);},});} else {console.log('Cannot load jQuery library');}} function _(el) {return document.getElementById(el);}function upload() {var file = _('firmware').files[0];var formdata = new FormData();formdata.append('firmware', file);var ajax = new XMLHttpRequest();ajax.upload.addEventListener('progress', progressHandler, false);ajax.addEventListener('load', completeHandler, false);ajax.addEventListener('error', errorHandler, false);ajax.addEventListener('abort', abortHandler, false);ajax.open('POST', 'doUpdate');ajax.send(formdata);}function progressHandler(event) {_('loadedtotal').innerHTML = 'Uploaded ' + event.loaded + ' bytes of ' + event.total;var percent = (event.loaded / event.total) * 100;_('progressBar').value = Math.round(percent);_('status').innerHTML = Math.round(percent) + '&percnt; uploaded... please wait';}function reloadAdmin() {window.location.href = '/update';}function completeHandler(event) {_('status').innerHTML = event.target.responseText;_('progressBar').value = 0;setTimeout(reloadAdmin, 20000);}function errorHandler(event) {_('status').innerHTML = 'Upload Failed';}function abortHandler(event) {_('status').innerHTML = 'Upload Aborted';}</script><h1>Arska firmware and filesystem update</h1><div class='indent'><p><a href='/settings?format=file'>Backup configuration</a> before starting upgrade.</p><br /></div><div id='div_upd1'><h3>Upload firmware files</h3><div class='indent'><p>Download files from <a href='https://iot.netgalleria.fi/arska-install/'>the installation page</a> or build from <a href='https://github.com/Netgalleria/arska-node'>the source code</a>. Update software (firmware.bin) first and filesystem (littlefs.bin) after that if not automatically updated. After update check version data from the bottom of the page - update could be succeeded even if you get an error message.</p><form id='frm1' method='post' enctype='multipart/form-data'><input type='file' name='firmware' id='firmware' onchange='upload()' /><br /><progress id='progressBar' value='0' max='100' style='width: 250px;'></progress><h2 id='status'></h2><p id='loadedtotal'></p></form></div></div>Current versions:<br /><table><tr><td>Firmware:</td><td><span id='ver_sw'>*</span></td></tr><tr><td>Filesystem:</td><td><span id='ver_fs'>*</span></td></tr></table><br /><a href='/'>Return to Arska</a></body></html>";
#define U_PART U_SPIFFS
/**
 * @brief Sends update form (url: /update)
 *
 * @param request
 */
void onWebUpdatePost(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();

  update_release_selected = request->getParam("release", true)->value();
  if (!(update_release_selected.equals(String(VERSION_BASE))))
  {
    todo_in_loop_update_firmware_partition = true;
    Serial.println(update_release_selected);
    AsyncWebServerResponse *response = request->beginResponse(302, "text/html", PSTR("<html><body>Please wait while the device updates. This can take several minutes.</body></html>"));
    request->send(response);
  }
  else
  {
    request->redirect("/update");
  }
}

#endif // OTA_DOWNLOAD_ENABLED

#ifdef OTA_UPDATE_ENABLED

/**
 * @brief Returns update form from memory variable. (no littlefs required)
 *
 * @param request
 */
void onWebUpdateGet(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();
  todo_in_loop_get_releases = true;
  // request->send_P(200, "text/html", update_page_html);
  request->send(200, "text/html", update_page_html);
}

/**
 * @brief Process update chunks
 *
 * @param request
 * @param filename
 * @param index
 * @param data
 * @param len
 */
void handleFirmwareUpdate(AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data, size_t len, bool final)
{
  io_tasks(STATE_UPDATING);
  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();

  if (!index) // first
  {
    Serial.println("Update");

    (void)request->contentLength(); // Suppress unused variable warning
    int cmd = (filename.indexOf("firmware") > -1) ? U_FLASH : U_PART;
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, cmd))
    {
      Update.printError(Serial);
    }
  }

  if (Update.write(data, len) != len)
  {
    Update.printError(Serial);
  }

  if (final)
  {
    AsyncWebServerResponse *response = request->beginResponse(302, "text/plain", PSTR("Please wait while the device reboots"));
    response->addHeader("REFRESH", "15;URL=/");
    request->send(response);
    if (!Update.end(true))
    {
      Update.printError(Serial);
    }
    else
    {
      Serial.println("Update complete");
      if (Serial)
        Serial.flush();

      WiFi.disconnect();
      log_msg(MSG_TYPE_FATAL, "Restarting after firmware update.", true);
      create_shadow_settings();
      prices->clear_store(true);
      delay(2000);
      ESP.restart();
    }
  }
}

#endif

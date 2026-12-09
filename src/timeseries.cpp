#include "arska_common.h"

timeSeries::timeSeries(uint8_t id, time_t start, int n, uint16_t resolution_sec, T init_value)
{
  id_ = id;
  init_value_ = init_value;
  store.start = start;
  store.n = n;
  store.resolution_sec = resolution_sec;
  // store.init_value = init_value;
  clear_store(false);
}
void timeSeries::fill_gaps()
{
  // Fill potentially missing points with revious data point value
  T last_defined_value = VARIABLE_LONG_UNKNOWN;
  Serial.printf(PSTR("DEBUG timeSeries::fill_gaps starting\n"));

  for (int store_idx = 0; store_idx < store.n; store_idx++)
  {
    if (store.arr[store_idx] == VARIABLE_LONG_UNKNOWN && last_defined_value > VARIABLE_LONG_UNKNOWN)
    {
      //   Serial.printf(PSTR("DEBUG timeSeries::fill_gaps %d -> %d\n"), i, last_defined_value);
      store.arr[store_idx] = last_defined_value;
    }
    else
    {
      last_defined_value = store.arr[store_idx];
    }
  }
}

// T operator [](int i) const    {return registers[i];}
void timeSeries::clear_store(bool reset_cache)
{
  store.min_value_idx = store.n;
  store.max_value_idx = -1;

  Serial.printf(PSTR("%d\n"), store.n);
  for (int store_idx = 0; store_idx < store.n; store_idx++)
  {
    store.arr[store_idx] = init_value_;
  }
  store.last_update_ts = 0;
  if (reset_cache)
  {
    save_to_cache(0);
  }
};
/**
 * @brief Save timeseries to cache (non-volatile memory)
 *
 * @param expires Expiry timestamp of the data
 * @return true
 * @return false
 */
bool timeSeries::save_to_cache(time_t expires) // save to nvs,true if successfull
{
  store.expires = expires;
  nvs_handle_t my_handle;
  esp_err_t err;
  char key[64];
  snprintf(key, sizeof(key), "TS%du", (int)id_);

  // Open
  err = nvs_open(STORAGE_NAMESPACE, NVS_READWRITE, &my_handle);
  if (err != ESP_OK)
    return false;

  // Write blob
  err = nvs_set_blob(my_handle, key, &this->store, sizeof(store));
  if (err != ESP_OK)
    return false;

  // Commit
  err = nvs_commit(my_handle);
  if (err != ESP_OK)
    return false;
  // Close

  nvs_close(my_handle);
  Serial.printf("save_to_cache, wrote time series %d, %lld - %lld,  expiration %lld, size %zu\n", (int)id_, (long long)start(), (long long)end(), (long long)expires, sizeof(store));
  //  if (id_==0) Serial.printf("save_to_cache, got time series %d, expiration %lu,  store.min_value_idx %d, store.max_value_idx %d\n", (int)id_, store.expires, store.min_value_idx, store.max_value_idx);

  return true;
}

/**
 * @brief  read from cache, true if succesfull and not expired
 *
 * @param expires expiry timestamp, expired data is not valid
 * @return true if found and not expired
 * @return false
 */
bool timeSeries::read_from_cache(time_t expire_not_before) //  https://github.com/espressif/esp-idf/blob/b4268c874a4cf8fcf7c0c4153cffb76ad2ddda4e/examples/storage/nvs_rw_blob/main/nvs_blob_example_main.c
{
  nvs_handle_t my_handle;
  char key[64];
  snprintf(key, sizeof(key), "TS%du", (int)id_);
  esp_err_t err;
  // Open
  err = nvs_open(STORAGE_NAMESPACE, NVS_READWRITE, &my_handle);
  if (err != ESP_OK)
    return false;

  // Read run time blob
  size_t required_size = 0; // value will default to 0, if not set yet in NVS
  // obtain required memory space to store blob being read from NVS
  err = nvs_get_blob(my_handle, key, NULL, &required_size);
  if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
    return false;
  if (required_size != sizeof(store))
  {
    printf("Not matching store data!\n");
    return false;
  }
  else
  {
    err = nvs_get_blob(my_handle, key, &store, &required_size);
    if (err != ESP_OK)
    {
      return false;
    }
  }
  // Close
  nvs_close(my_handle);
  Serial.printf("read_from_cache, read time series %d, %lld - %lld,  expiration %lld, size: %zu\n", (int)id_, (long long)start(), (long long)end(), (long long)store.expires, required_size);
  return (store.expires > expire_not_before); // check expiration
};

void timeSeries::set(time_t ts, T new_value)
{
  int store_idx = get_idx(ts);
  if (store_idx == -1)
    return;

  store.arr[store_idx] = new_value;
  store.min_value_idx = min(store.min_value_idx, store_idx);
  store.max_value_idx = max(store.max_value_idx, store_idx);

  store.last_update_ts = time(nullptr);
};

void timeSeries::set_by_pos(int store_idx, T new_value)
{
  store.arr[store_idx] = new_value;
  store.min_value_idx = min(store.min_value_idx, store_idx);
  store.max_value_idx = max(store.max_value_idx, store_idx);
  store.last_update_ts = time(nullptr);
};
int timeSeries::get_idx(time_t ts)
{
  int index_candidate = (ts - store.start) / store.resolution_sec;

  if (index_candidate < 0 || index_candidate >= store.n)
  {
    if (abs(index_candidate) > store.n * 10)
    { // something wrong
      Serial.printf("***Invalid timeSeries (%d) index %d, ts %lld, start_ %lld\n", (int)id_, index_candidate, (long long)ts, (long long)store.start);
    }
    // Serial.printf("DEBUG -1 --- get_idx (%d),ts %ld, store.start %ld, index_candidate %d \n", (int)id_, ts, store.start, index_candidate);

    return -1;
  }
  else
  {
    //    Serial.printf("DEBUG get_idx (%d),ts %ld, store.start %ld, index_candidate %d \n", (int)id_, ts, store.start, index_candidate);
    return index_candidate;
  }
};
time_t timeSeries::last_set_period_ts()
{
  return store.start + store.max_value_idx * store.resolution_sec;
};

T timeSeries::get(time_t ts = time(nullptr))
{
  int store_idx = get_idx(ts);
  if (store_idx == -1)
    return init_value_;
  else
    return store.arr[store_idx];
}
T timeSeries::get_by_pos(int store_idx)
{
  if (store_idx < 0 || store_idx >= store.n)
    return init_value_;
  else
    return store.arr[store_idx];
}

T timeSeries::get(time_t ts, T default_value)
{
  int store_idx = get_idx(ts);
  if (store_idx == -1)
    return default_value;
  else
    return store.arr[store_idx];
}

T timeSeries::avg(time_t start_ts, time_t end_ts_incl)
{
  return sum(start_ts, end_ts_incl) / ((end_ts_incl - start_ts) / store.resolution_sec + 1);
}

void timeSeries::stats(time_t ts, time_t start_ts, time_t end_ts_incl, T *avg_, T *differs_avg, long *ratio_avg)
{
  yield();
  Serial.printf("stats ts %lld, start_ts %lld, end_ts_incl %lld, 15-mins %ld \n", (long long)ts, (long long)start_ts, (long long)end_ts_incl, (long)(get_netting_period_start_time(end_ts_incl) - get_netting_period_start_time(start_ts)) / 900 + 1);
  *avg_ = avg(start_ts, end_ts_incl);
  *differs_avg = get(ts) - *avg_;
  T suma = sum(start_ts, end_ts_incl);
  int64_t ratio_avg_calc;
  if (abs(suma) > 0)
  {
    //  *ratio_avg = ((end_ts_incl - start_ts) / resolution_sec() + 1) * (int64_t)(get(ts) * 1000) / suma;
    ratio_avg_calc = ((end_ts_incl - start_ts) / resolution_sec() + 1) * (int64_t)(get(ts) * 1000) / suma; // avoid memory overflow with int64_t in the calculation
    *ratio_avg = ratio_avg_calc;
  }
  else
    *ratio_avg = VARIABLE_LONG_UNKNOWN;
}

int32_t timeSeries::sum(time_t start_ts, time_t end_ts_incl)
{ // TODO: check DST change nights
  int32_t cum_sum = 0;
  int start_idx = max(0, get_idx(start_ts));            // filter out  -1 idx
  int end_idx = min(get_idx(end_ts_incl), store.n - 1); // max index store.n -1
  if (start_idx <= end_idx)
  {
    for (int store_idx = start_idx; store_idx <= end_idx; store_idx++)
      cum_sum += store.arr[store_idx];
  }
  return cum_sum;
}

int32_t timeSeries::sum()
{
  return sum(store.start, store.start + (store.n - 1) * store.resolution_sec);
}

void timeSeries::debug_print(time_t start_ts, time_t end_ts_incl, bool print_rows = true)
{
  Serial.printf("Debug print store.start %lld -> %lld, store.resolution_sec %ld, store.n: %d ,idx: %d - %d , init_value %d\n", (long long)start_ts, (long long)end_ts_incl, (long long)store.resolution_sec, (int)((end_ts_incl - start_ts) / store.resolution_sec + 1), store.min_value_idx, store.max_value_idx, init_value_);

  yield();
  if (print_rows)
  {
    for (int store_idx = 0; store_idx < store.n; store_idx++)
    {
      Serial.printf("%d, %lld  ", store_idx, (long long)(store.start + store_idx * store.resolution_sec));
      Serial.println(store.arr[store_idx]);
    }
  }
  Serial.print("Cumulative sum:");
  Serial.println(sum(start_ts, end_ts_incl));
  Serial.print("Avg:");
  Serial.println(avg(start_ts, end_ts_incl));
}

void timeSeries::debug_print(bool rows)
{
  debug_print(store.start, store.start + (store.n - 1) * store.resolution_sec, rows);
}

// Set time series start time saving existing values when in new series
void timeSeries::set_store_start(time_t new_start)
{
  int index_delta = (int)((store.start - new_start) / store.resolution_sec);
  // Serial.printf("DEBUG set_store_start  %lld -> %lld, index_delta %d\n", (long long)store.start, (long long)new_start, index_delta);
  if (index_delta == 0)
    return;

  store.start = new_start;
  yield();

  if (abs(index_delta) >= store.n)
  {
    // huge shift, nothing to save, just init
    clear_store(false);
  }
  else if (index_delta < 0)
  {
    if (store.min_value_idx != store.n)
    {
      store.min_value_idx = max(store.min_value_idx + index_delta, 0);
    }

    store.max_value_idx = max(store.max_value_idx + index_delta, -1);

    for (int store_idx = 0; store_idx < store.n; store_idx++)
    {
      if ((store_idx - index_delta >= 0) && (store_idx - index_delta < store.n))
        store.arr[store_idx] = store.arr[store_idx - index_delta];
      else
        store.arr[store_idx] = init_value_;
    }
  }
  else if (index_delta > 0)
  {
    store.min_value_idx = min(store.max_value_idx + index_delta, store.n);
    if (store.max_value_idx != -1)
    {
      store.max_value_idx = min(store.max_value_idx + index_delta, store.n - 1);
    }

    for (int store_idx = store.n - 1; store_idx >= 0; store_idx--)
    {
      if (store_idx - index_delta >= 0 && store_idx - index_delta < store.n)
        store.arr[store_idx] = store.arr[store_idx - index_delta];
      else
        store.arr[store_idx] = init_value_;
    }
  }
  //    Serial.println(PSTR("DEBUG set_store_start ended"));
}

int timeSeries::get_period_rank(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool descending)
{
  yield();
  int rank = 1;
  int start_idx = max(0, get_idx(start_ts));
  int end_idx = min(get_idx(end_ts_incl), store.n - 1); // 12.4.25 -1 added
  int this_period_idx = get_idx(period_ts);
  Serial.printf("get_period_rank (id:%d) period_ts %lld, start_idx %d, this_period_idx %d, end_idx %d,start_ts %lld,  end_ts_incl %lld, 15-mins %ld\n", id, (long long)period_ts, start_idx, this_period_idx, end_idx, (long long)start_ts, (long long)end_ts_incl, (get_netting_period_start_time(end_ts_incl) - get_netting_period_start_time(start_ts)) / 900 + 1);

  if (start_idx <= this_period_idx && this_period_idx <= end_idx)
  {
    for (int i = start_idx; i <= end_idx; i++)
    {
      // TODO: should it be <= to have 24 as 0 rank
      if (store.arr[i] < store.arr[this_period_idx] && i != this_period_idx)
      {
        //  Serial.printf("%d: %d < %d \n", i, store.arr[i], store.arr[this_period_idx]);
        rank++;
      }
    }
    Serial.printf("rank: %d\n", rank);

    if (descending)
      return end_idx - start_idx + 2 - rank;
    else
      return rank;
  }
  else
    return (int)VARIABLE_LONG_UNKNOWN; // return undefined in error, was -1;

  yield();
  return rank;
}
// WiP
int timeSeries::get_period_rank_hour(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool descending)
{
  if (store.resolution_sec == SECONDS_IN_HOUR)
  {
    return get_period_rank(id, period_ts, start_ts, end_ts_incl, descending);
  }

  yield();
  time_t period_hour_ts = int(period_ts / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  time_t start_hour_ts = int(start_ts / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  time_t end_hour_ts_incl = int(end_ts_incl / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  int hours_in_range = (end_hour_ts_incl - start_hour_ts) / SECONDS_IN_HOUR + 1;

  Serial.printf("get_period_rank_hour (id:%d) period_hour_ts %lld, start_hour_ts %lld, end_hour_ts_incl %lld, hours_in_range %d\n", id, (long long)period_hour_ts, (long long)start_hour_ts, (long long)end_hour_ts_incl, hours_in_range);

  int rank = 1;

  // Remove unused variable period_avg
  // T period_avg;
  //
  // period_avg = avg(start_hour_ts, start_hour_ts + SECONDS_IN_HOUR - 1);

  // Serial.printf("get_period_rank period_ts %ld, start_idx %d, this_period_idx %d, end_idx %d\n", period_ts, start_idx, this_period_idx, end_idx);

  if (start_hour_ts <= period_hour_ts && period_hour_ts <= end_ts_incl)
  {
    for (time_t hour_ts = start_hour_ts; hour_ts <= end_ts_incl; hour_ts += SECONDS_IN_HOUR)
    {
      // TODO: should it be <= to have 24 as 0 rank
      // if (store.arr[i] < store.arr[this_period_idx] && i != this_period_idx)
      if (hour_ts != period_hour_ts && avg(hour_ts, hour_ts + SECONDS_IN_HOUR - 1) < avg(period_hour_ts, period_hour_ts + SECONDS_IN_HOUR - 1))
      {
        //  Serial.printf("%d < %d \n",avg(hour_ts,hour_ts+SECONDS_IN_HOUR-1),avg(period_hour_ts,period_hour_ts+SECONDS_IN_HOUR-1));
        rank++;
      }
    }

    // #pragma message("Test descending for future use")
    if (descending)
      return hours_in_range - rank + 1;
    else
      return rank;
  }
  else
    return (int)VARIABLE_LONG_UNKNOWN; // return undefined in error, was -1;

  yield();
  return rank;
}

void timeSeries::apply_pricemodifier(bool debug)
{

  time_t start_ts;
  bool hour_modified;
  if (s.pricemod == 0)
  { //
    return;
  }

  for (int store_idx = 0; store_idx < store.n; store_idx++)
  {
    start_ts = store.start + store_idx * store.resolution_sec;
    localtime_r(&start_ts, &tm_struct);
    //  if (((g_settings["pricemod_hours"] & (1 << (i))) != 0)) {

    hour_modified = s.pricemod_hours & (1 << tm_struct.tm_hour);
    if (hour_modified && store.arr[store_idx] > VARIABLE_LONG_UNKNOWN)
    { // skip special values
      store.arr[store_idx] += s.pricemod * 100;
    }
    if (debug)
    {
      Serial.printf("%d, %lld  hour %d  %s", store_idx, (long long)start_ts, tm_struct.tm_hour, hour_modified ? "M" : " ");
      Serial.println(store.arr[store_idx]);
    }
  }
};

// Time series globals
timeSeries solar_forecast(1, 0, 72, SOLAR_FORECAST_RESOLUTION_SEC, 0);
timeSeries wind_forecast(2, 0, 72, SOLAR_FORECAST_RESOLUTION_SEC, 0);

// TimeSeries pointed by prices used in calculations, by prices_in in price import, swapped when import ready
timeSeries prices1(0, 0, MAX_PRICE_PERIODS, PRICE_RESOLUTION_SEC, VARIABLE_LONG_UNKNOWN);
timeSeries prices2(0, 0, MAX_PRICE_PERIODS, PRICE_RESOLUTION_SEC, VARIABLE_LONG_UNKNOWN);
timeSeries *prices = &prices2;
timeSeries *prices_in = &prices1;
timeSeries *prices_tmp;

// Swap when new price info succesfully received
void swap_price_timeseries()
{
  Serial.printf(PSTR("DEBUG Swapping price series %p with incoming series %p\n"), (void*)prices, (void*)prices_in);
}
  prices_tmp = prices_in;
  prices_in = prices;
  prices = prices_tmp;
}

/**
 * @brief Returns start time of period of given time stamp (first second of an hour if 60 minutes netting period) ,
 *
 * @param ts
 * @return long
 */
time_t get_netting_period_start_time(time_t ts)
{
  return (long)(ts / (NETTING_PERIOD_SEC)) * (NETTING_PERIOD_SEC);
}


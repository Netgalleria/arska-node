#include "arska_common.h"

Variables::Variables()
{
  for (int variable_idx = 0; variable_idx < VARIABLE_COUNT_TOTAL; variable_idx++)
    variables[variable_idx].val_l = VARIABLE_LONG_UNKNOWN;

#ifdef STATUS_VARIABLES_ENABLED
  // Initiated channel status variables, WiP
  uint16_t variable_id = VARIABLE_CHANNEL_STATUS_BASE_0 + 1;
  for (int variable_idx = VARIABLE_COUNT; variable_idx < VARIABLE_COUNT_TOTAL; variable_idx++)
  {
    variables[variable_idx].id = variable_id++;
    variables[variable_idx].type = CONSTANT_TYPE_INT;
    variables[variable_idx].bitmask_config = CONSTANT_BITMASK_NONE;
    //  variables[variable_idx].val_l = VARIABLE_LONG_UNKNOWN;
  }
#endif
}
/**
 * @brief Rotates history variables value in the array to one index down, 0 earliest, MAX_HISTORY_PERIODS - 1 is current
 *
 */
void Variables::rotate_period()
{
  // rotate to variable history
  Serial.println("Variables::rotate_period");
  for (int v_idx = 0; v_idx < HISTORY_VARIABLE_COUNT; v_idx++)
  {
    variable_history[v_idx][MAX_HISTORY_PERIODS - 1] = this->get_l(history_variables[v_idx]);
    for (int h_idx = 0; (h_idx + 1) < MAX_HISTORY_PERIODS; h_idx++)
      variable_history[v_idx][h_idx] = variable_history[v_idx][h_idx + 1];
    if (history_variables[v_idx] != VARIABLE_SOC_BASE_0)    // init soc with last period value
      variable_history[v_idx][MAX_HISTORY_PERIODS - 1] = 0; // current period
  }
  this->set(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, 0L); // DO WE NEED THIS?
}

/**
 * @brief Returns true if variable is set e.g. then value is not VARIABLE_LONG_UNKNOWN
 *
 * @param id
 * @return true
 * @return false
 */
bool Variables::is_set(int id)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    return (variables[variable_idx].val_l != VARIABLE_LONG_UNKNOWN);
  }
  return false;
}
/**
 * @brief Set unconverted internal variable value
 *
 * @param id variable id
 * @param val_l variable unconverted internal value
 */
void Variables::set(int id, long val_l)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    variables[variable_idx].val_l = val_l;
    // update history
    int v_h_idx = get_variable_history_idx(id);
    if (v_h_idx != -1)
      variable_history[v_h_idx][MAX_HISTORY_PERIODS - 1] = val_l;
  }
}
/**
 * @brief Set variable unknown/not available
 *
 * @param id variable id
 */
void Variables::set_NA(int id)
{
  set(id, (long)VARIABLE_LONG_UNKNOWN);
}

/**
 * @brief Set variable value (float to be converted to internal value)
 *
 * @param id variable id
 * @param val_f variable float value
 */
void Variables::set(int id, float val_f)
{
  this->set(id, this->float_to_internal_l(id, val_f));
}

/**
 * @brief Get variable store value without conversions
 *
 * @param id
 * @return long
 */
long Variables::get_l(int id)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    return variables[variable_idx].val_l;
  }
  return -1;
}
/**
 * @brief Get variable store value without conversions, default value if undefined
 *
 * @param id
 * @param default_val
 * @return long
 */
long Variables::get_l(int id, long default_val)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    if (variables[variable_idx].val_l == VARIABLE_LONG_UNKNOWN)
      return default_val;
    else
      return variables[variable_idx].val_l;
  }
  return -1;
}

/**
 * @brief Converts/returns a float value to variable internal long value. Conversion depends on the variable
 *
 * @param id
 * @param val_float
 * @return long
 */
long Variables::float_to_internal_l(int id, float val_float)
{
  variable_st var;
  int variable_idx = get_variable_by_id(id, &var);
  float add_in_round = val_float < 0 ? -0.5 : 0.5;
  if (variable_idx != -1)
  {
    if (var.type < 10)
    {
      return (long)int(val_float * pow(10, var.type) + add_in_round);
    }
    else if ((var.type == CONSTANT_TYPE_CHAR_2) || (var.type == CONSTANT_TYPE_CHAR_4))
    {
      return (long)int(val_float + add_in_round);
    }
  }
  return -1;
}
//
/**
 * @brief Converts given value to float based on variable definition
 *
 * @param id
 * @param const_in
 * @return float
 */
/*
float Variables::const_to_float(int id, long const_in)
{
  variable_st var;
  if (var.type < 10)
  {
    return const_in / pow(10, var.type);
  }
  else if ((var.type == CONSTANT_TYPE_CHAR_2) || (var.type == CONSTANT_TYPE_CHAR_4))
  {
    return (float)const_in;
  }
  return -1;
}
*/
/**
 * @brief Returns variable value as string, format depends on variable type
 *
 * @param id
 * @param strbuff
 * @param use_overwrite_val
 * @param overwrite_val
 * @param buffer_length
 * @return int
 */
int Variables::to_str(int id, char *strbuff, bool use_overwrite_val, long overwrite_val, size_t buffer_length)
{
  variable_st var;
  int variable_idx = get_variable_by_id(id, &var);
  long val_l;

  if (variable_idx != -1)
  {
    if (use_overwrite_val)
      val_l = overwrite_val;
    else
      val_l = var.val_l;
    if (val_l == VARIABLE_LONG_UNKNOWN)
    {
      strncpy(strbuff, "null", buffer_length);
      return -1;
    }
    if (var.type < 10)
    {
      float val_f = val_l / pow(10, var.type);
      dtostrf(val_f, 1, var.type, strbuff);
      return strlen(strbuff);
    }
    else if (var.type == CONSTANT_TYPE_CHAR_4)
    {                                 // 4 char number, 0 padding, e.g. hhmm
                                      //   sprintf(strbuff, "%04ld", val_l);
      sprintf(strbuff, "%ld", val_l); // kokeiltu ilman paddingiä
      return strlen(strbuff);
    }
    else if (var.type == CONSTANT_TYPE_CHAR_2)
    { // 2 char number, 0 padding, e.g. hh

      sprintf(strbuff, "%ld", val_l); // kokeiltu ilman paddingiä
      return strlen(strbuff);
    }
    else if (var.type == CONSTANT_TYPE_BOOLEAN_NO_REVERSE || var.type == CONSTANT_TYPE_BOOLEAN_REVERSE_OK)
    {
      sprintf(strbuff, "%s", (var.val_l == 1) ? "true" : "false");
      return strlen(strbuff);
    }
  }
  strncpy(strbuff, "null", buffer_length);
  return -1;
}
/**
 * @brief Returns variable value as float.
 *
 * @param id
 * @return float
 */
float Variables::get_f(int id)
{
  variable_st var;
  int variable_idx = get_variable_by_id(id, &var);
  if (variable_idx != -1)
  {
    if (var.type < 10)
    {
      return (float)(var.val_l / pow(10, var.type));
    }
  }
  Serial.printf("get_f var with id %d not found.\n", id);
  return -1;
}
/**
 * @brief Returns variable index (variable_idx) for accessing directly the variable array.
 *
 * @param id
 * @return int
 */
int Variables::get_variable_index(int id)
{
  int var_count = (int)(sizeof(variables) / sizeof(variable_st));
  // Serial.printf("get_variable_index var_count: %d, ( %d /  %d ) \n",var_count,sizeof(variables),sizeof(variable_st));
  for (int variable_idx = 0; variable_idx < var_count; variable_idx++)
  {
    if (id == variables[variable_idx].id)
      return variable_idx;
  }
  return -1;
}

/**
 * @brief Returns variable index (idx) and copies variable content to given memory address
 *
 * @param id
 * @param variable
 * @return int
 */
int Variables::get_variable_by_id(int id, variable_st *variable)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    memcpy(variable, &variables[variable_idx], sizeof(variable_st));
    return variable_idx;
  }
  else
  {
    return -1;
  }
}

// [EXTRACTED -> src/timeseries.cpp (orig lines 2239-2695)]
// experimental with channel_idx, resolve ch_counters reference
/**
 * @brief Return cumulative recorded history uptime minutes of given channel and nbr of history period
 *
 * @param channel_idx
 * @param periods
 * @return long
 */
long channel_history_cumulative_minutes(int channel_idx, int periods)
{
  time_t now_local = time(nullptr);
  time_t current_period_start_ts = get_netting_period_start_time(now_local);

  // u32_t util_history_pros_cum;
  u32_t history_cum_secs;
  // u32_t period_time_ts;
  time_t period_start = 0, period_end;
  u32_t periods_from_current;

  // ch_counters.update_utilization(channel_idx);
  ch_counters.update_times(channel_idx);

  // this period
  // period_time_ts = now_local - max(current_period_start_ts, processing_started_ts);
  history_cum_secs = ch_counters.get_period_uptime(channel_idx);

  for (int h_idx = MAX_HISTORY_PERIODS - 2; h_idx > MAX_HISTORY_PERIODS - periods - 1; h_idx--)
  {
    periods_from_current = MAX_HISTORY_PERIODS - 1 - h_idx;
    period_end = (current_period_start_ts - (periods_from_current - 1) * NETTING_PERIOD_SEC);

    // period_start = max(processing_started_ts, (period_end - 3600));

    if (period_end < processing_started_ts) // not yet history from that
      continue;
    // period_time_ts = period_end - period_start;

    // util_history_pros_cum += channel_history[channel_idx][h_idx] * period_time_ts / 3600;
    history_cum_secs += channel_history_s[channel_idx][h_idx];
  }
  /*
  if (channel_idx == 0)
  { // debug
    Serial.printf("cumulative minutes: ch %d, periods %d, first period_start %lu, minutes %d\n", channel_idx, periods, period_start, (history_cum_secs + 30) / 60);
  }
  */
  return (long)((history_cum_secs + 30) / 60);
}

time_t get_block_start_ts(const time_t time)
{
  localtime_r(&time, &tm_struct_l);
  int block_start_before_this_idx = (24 + tm_struct_l.tm_hour - FIRST_BLOCK_START_HOUR) % DAY_BLOCK_SIZE_HOURS;
  return ((time / SECONDS_IN_HOUR) * SECONDS_IN_HOUR - block_start_before_this_idx * SECONDS_IN_HOUR);
}

/**
 * @brief Returns variable index (variable_idx) and copies variable content to given memory address based on variable id and channel idx
 *
 * @param id
 * @param variable
 * @param channel_idx
 * @return int
 */
int Variables::get_variable_by_id(int id, variable_st *variable, int channel_idx)
{
  int variable_idx = get_variable_index(id);
  int now_nth_period_in_block;

  if (variable_idx != -1)
  {
    memcpy(variable, &variables[variable_idx], sizeof(variable_st));

    // experimental channel variables
    if (id == VARIABLE_CHANNEL_UTIL_PERIOD)
    {
      variable->val_l = (long)(ch_counters.get_period_uptime(channel_idx) + 30) / 60;
    }
    else if (id == VARIABLE_CHANNEL_UTIL_8H) // update value for channel variables
    {                                        // 8h utilization
      variable->val_l = channel_history_cumulative_minutes(channel_idx, (8 * PERIODS_IN_HOUR));
    }
    else if (id == VARIABLE_CHANNEL_UTIL_24H) // update value for channel variables
    {                                         // 24h utilization
      variable->val_l = channel_history_cumulative_minutes(channel_idx, (24 * PERIODS_IN_HOUR));
    }
    /*   else if (VARIABLE_CHANNEL_UTIL_BLOCK_0 <= id && id <= VARIABLE_CHANNEL_UTIL_BLOCK_M2_0) //155 and 156 no in use, only 157
       //157 Channel uptime (minutes) during the current and two previous blocks
       {
         now_nth_period_in_hour = (current_period_start_ts - get_block_start_ts(current_period_start_ts)) / SECONDS_IN_HOUR;
       variable->val_l = channel_history_cumulative_minutes(channel_idx, now_nth_period_in_hour + (id - VARIABLE_CHANNEL_UTIL_BLOCK_0) * DAY_BLOCK_SIZE_HOURS); // this block hours + optional previous blocks
      }*/
    else if (id == VARIABLE_CHANNEL_UTIL_BLOCK_M2_0) // 157 Channel uptime (minutes) during the current and two previous blocks
    {
      now_nth_period_in_block = (current_period_start_ts - get_block_start_ts(current_period_start_ts)) / NETTING_PERIOD_SEC + 1;
      /* if (channel_idx == 0)
      { // DEBUG
        Serial.printf("VARIABLE_CHANNEL_UTIL_BLOCK_M2_0 now_nth_period_in_block %d, current_period_start_ts %lu, get_block_start_ts(current_period_start_ts) %lu\n", now_nth_period_in_block, current_period_start_ts, get_block_start_ts(current_period_start_ts));
      }
      */
      variable->val_l = channel_history_cumulative_minutes(channel_idx, now_nth_period_in_block + DAY_BLOCK_SIZE_PERIODS * 2); // this block hours + 2 previous blocks
    }
    else if (id == VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION)
    {
      uint32_t load_watt_seconds = 0;
      if (0 <= channel_idx)
      {
        ch_counters.update_times(channel_idx);
      }
      for (int channel_idx_local = 0; channel_idx_local < CHANNEL_COUNT; channel_idx_local++)
      {
        if (s.ch[channel_idx_local].type != 0) // do not count where no defined relay
          load_watt_seconds += ch_counters.get_period_uptime(channel_idx_local) * s.ch[channel_idx_local].load;
      }
      variable->val_l = (long)(load_watt_seconds / SECONDS_IN_HOUR);
      // update also to mem array for later use
      variables[variable_idx].val_l = variable->val_l;
    }

    return variable_idx;
  }
  else
  {
    return -1;
  }
}

/**
 * @brief Copies variable (given by idx/location index) content to given  memory address
 *
 * @param idx variable idx
 * @param variable memory pointer
 */
void Variables::get_variable_by_idx(int variable_idx, variable_st *variable)
{
  memcpy(variable, &variables[variable_idx], sizeof(variable_st));
}

/**
 * @brief Check if statement is true
 * @details  Checks current variable value with statement operatoe and constant value
 *
 * @param statement
 * @param default_value
 * @return true
 * @return false
 */
bool Variables::is_statement_true(statement_st *statement, bool default_value, int channel_idx)
{
  // kelaa operaattorit läpi, jos löytyy match niin etene sen kanssa, jos ei niin palauta default
  variable_st var;
  bool result = false;
  if (statement->variable_id == -1)
  {
    return default_value;
  }

  int variable_idx = get_variable_by_id(statement->variable_id, &var, channel_idx); // if channel variable, updates it
  if ((variable_idx == -1))
    return default_value;

  oper_st oper = {};
  for (int oper_idx = 0; oper_idx < OPER_COUNT; oper_idx++)
  {
    if (opers[oper_idx].id == statement->oper_id)
    {
      oper = opers[oper_idx];
      break;
    }
  }

  if (oper.multiselect)
  {
    int elem_count = variables[variable_idx].bitmask_config % 100;
    u_int32_t cur_idx_value;
    // hours are 0-indexed(range: 0..), the others 1-indexed (range: 1..)
    if (int(variables[variable_idx].bitmask_config / 100) == 3)
    {
      cur_idx_value = var.val_l;
    }
    else
    {
      cur_idx_value = var.val_l - 1;
    }
    for (int i = 0; (i < elem_count && i <= var.val_l); i++)
    {
      // 1) i:th bit in constant is set, i.e. i:th element (0-indexed) in the list would make condition true
      // 2) variable value is i
      if ((bitRead(statement->const_val, i) == 1) && (cur_idx_value == i))
      {
        //   Serial.printf("DEBUG variable %d multiselect match const_val %ld, cur_idx_value %ud, i %d\n", statement->variable_id, statement->const_val, cur_idx_value, i);
        return true;
      }
    }
    // Serial.printf("DEBUG variable %d NO multiselect match const_val %ld\n", statement->variable_id, statement->const_val);
    return false; // if oper is multiselect no other rule apply
  }

  if (oper.has_value) // check only if variable is defined
  {
    if (oper.reverse)
      return (var.val_l == VARIABLE_LONG_UNKNOWN);
    else
      return (var.val_l != VARIABLE_LONG_UNKNOWN);
  }

  // we want to have value, but it is undefined so return default
  if ((var.val_l == VARIABLE_LONG_UNKNOWN))
    return default_value;

  if (oper.boolean_only)
    result = (var.val_l == 1);
  else
  {
    // checking if variable value is equal to statement constant ,
    if (oper.eq && var.val_l == statement->const_val)
      result = true;
    // handles lest than, greater than...
    if (oper.gt && var.val_l > statement->const_val)
      result = true;
  }

  // finally optional reverse
  if (oper.reverse)
    result = !result;

  return result;
}


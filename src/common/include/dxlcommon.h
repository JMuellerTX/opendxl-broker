/******************************************************************************
 * Copyright (c) 2018 McAfee, LLC - All Rights Reserved.
 *****************************************************************************/

/*
 * This header contains common definitions between core and DXL layers
 */

#ifndef DXLCOMMON_H_
#define DXLCOMMON_H_


#define MAXEVENTS 0x7FF

/** The longest topic (in bytes) that MQTT can carry, its length is sent as a 16 bit value */
#define MQTT_MAX_TOPIC_LEN 65535

/**
 * The most separators ('/') a topic can have. The work for a message grows with the number of
 * levels of its topic: each of them is looked up as a wildcard, for each recipient. (Mosquitto has
 * the same limit since CVE-2019-11779)
 */
#define MQTT_MAX_TOPIC_SEPARATORS 200

/**
 * Whether the length and the number of levels of a topic (or topic filter) are within the limits
 *
 * @param   topic The topic
 * @return  Whether the length and the number of levels of the topic are within the limits
 */
static inline bool dxl_is_topic_size_valid(const char* topic)
{
    unsigned int len = 0;
    unsigned int separators = 0;
    for(; topic && *topic; topic++){
        if(++len > MQTT_MAX_TOPIC_LEN) return false;
        if(*topic == '/' && ++separators > MQTT_MAX_TOPIC_SEPARATORS) return false;
    }
    return true;
}

#endif

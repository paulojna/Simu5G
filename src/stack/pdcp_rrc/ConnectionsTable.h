//
//                  Simu5G
//
// Authors: Giovanni Nardini, Giovanni Stea, Antonio Virdis (University of Pisa)
//
// This file is part of a software released under the license included in file
// "license.pdf". Please read LICENSE and README files before using it.
// The above files and the present reference are part of the software itself,
// and cannot be removed from it.
//

#ifndef _LTE_CONNECTIONSTABLE_H_
#define _LTE_CONNECTIONSTABLE_H_

#include <map>
#include <tuple>

#include "common/LteCommon.h"

namespace simu5g {

/**
 * @class ConnectionsTable
 * @brief Table to keep track of connections
 *
 * This is a table used by the RRC layer
 * to assign CIDs to different connections.
 * The table is in the format:
 *  ______________________________________________________
 * | srcAddr | dstAddr | typeOfService | Direction | LCID |
 *
 * A 4-tuple (plus direction) is used to check if connection was already
 * established and return the proper LCID, otherwise a
 * new entry is added to the table
 *
 * The table grows as needed. It used to have 2048 fixed places, and since entries
 * are never removed, a long run with many handovers and migrations filled it. A
 * search in a full table never ended, and the simulation froze.
 */
class ConnectionsTable
{
  public:
    ConnectionsTable() {}
    virtual ~ConnectionsTable() {}

    /**
     * find_entry() checks if an entry is in the
     * table and returns a proper number.
     *
     * @param srcAddr part of 4-tuple
     * @param dstAddr part of 4-tuple
     * @param typeOfService part of 4-tuple
     * @return value of LCID field in the table:
     *             - 0xFFFF if no entry was found
     *             - LCID if it was found
     */
    LogicalCid find_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService);

    /**
     * find_entry() checks if an entry is in the
     * table and returns a proper number.
     *
     * @param srcAddr part of 4-tuple
     * @param dstAddr part of 4-tuple
     * @param typeOfService part of 4-tuple
     * @param dir flow direction (DL/UL/D2D)
     * @return value of LCID field in the table:
     *             - 0xFFFF if no entry was found
     *             - LCID if it was found
     */
    LogicalCid find_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService, uint16_t dir);

    /**
     * create_entry() adds a new entry to the table
     *
     * @param srcAddr part of 4-tuple
     * @param dstAddr part of 4-tuple
     * @param typeOfService part of 4-tuple
     * @param LCID connection id to insert
     */
    void create_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService, LogicalCid lcid);

    /**
     * create_entry() adds a new entry to the table
     *
     * @param srcAddr part of 4-tuple
     * @param dstAddr part of 4-tuple
     * @param typeOfService part of 4-tuple
     * @param dir flow direction (DL/UL/D2D)
     * @param LCID connection id to insert
     */
    void create_entry(uint32_t srcAddr, uint32_t dstAddr, uint16_t typeOfService, uint16_t dir, LogicalCid lcid);

  private:
    /// Source address, destination address, type of service and direction
    typedef std::tuple<uint32_t, uint32_t, uint16_t, uint16_t> ConnectionKey;

    /// Direction of the entries created without one
    static constexpr uint16_t NO_DIRECTION = 0xFFFF;

    std::map<ConnectionKey, LogicalCid> table_;
};

} //namespace

#endif

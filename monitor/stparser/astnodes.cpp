/*
 * =====================================================================================
 *
 *       Filename:  astnodes.cpp
 *
 *    Description:  Implementations of AST node methods
 *
 *        Version:  1.0
 *        Created:  09/03/2026
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Ming Zhi( woodhead99@gmail.com )
 *   Organization:
 *
 *      Copyright:  2026 Ming Zhi( woodhead99@gmail.com )
 *
 *        License:  Licensed under GPL-3.0. You may not use this file except in
 *                  compliance with the License. You may find a copy of the
 *                  License at 'http://www.gnu.org/licenses/gpl-3.0.html'
 *
 * =====================================================================================
 */

#include "defines.h"
using namespace rpcf;
#include "stlexer.h"
#include "stclsids.h"
#include "astnodes.h"
#include <sstream>
#include <string_view>
#include <set>
#include "stsymtab.h"
#include "st_parser_ext.h"

#define BEGIN_CYCLIC_CHECK( _iClsid ) \
gint32 ret;\
if( CheckCyclic( _iClsid ) ) \
{ \
    ret = BeginResolve(); \
    if( ERROR( ret ) ) \
        return ret; \
    if( ret == 1 ) \
        return 0; \
}

#define END_CYCLIC_CHECK( _iClsid ) \
if( CheckCyclic( _iClsid ) ) \
    EndResolve( ret )

namespace stc
{

bool IsDerivedType( gint32 iType );
bool IsArrayType( gint32 iType );
bool IsStringType( gint32 iType );
bool IsRefType( gint32 iType );
bool IsRefType( CObjBase* pObj );

// Helper function to join vector of strings
static std::string JoinStrings(
    const std::vector< std::string >& vec,
    const std::string& strSep )
{
    std::ostringstream oss;
    for( size_t i = 0; i < vec.size(); i++ )
    {
        if( i > 0 ) oss << strSep;
        oss << vec[i];
    }
    return oss.str();
}


static stdstr g_strEmpty;
const stdstr& CStSymbolDeclNode::GetName() const
{
    if( m_pSymbol )
        return m_pSymbol->m_strName;
    return g_strEmpty;
}
// ========================================================================
// CStRootNode Implementation
// ========================================================================

ObjPtr CStRootNode::GetGlobalScope() const
{
    for( const auto& pDecl : m_vecDeclarations )
    {
        CStNamespaceDecl* pNs = pDecl;
        if( pNs != nullptr && pNs->IsGlobalScope() )
            return pDecl;
    }
    return nullptr;
}

std::string CStRootNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "RootNode{ declarations: " << m_vecDeclarations.size() << " }";
    return oss.str();
}

// ========================================================================
// CStInitialValueNode Implementation
// ========================================================================

std::string CStInitialValueNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "InitialValue{ type: ";
    switch( m_eInitType )
    {
        case initExpression: oss << "expression"; break;
        case initArray: oss << "array"; break;
        case initStruct: oss << "struct"; break;
    }
    oss << " }";
    return oss.str();
}

// ========================================================================
// CStDataTypeDeclNode Implementation
// ========================================================================

std::string CStDataTypeDeclNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "DataTypeDecl{ ";
    if( !m_vecTypeDecls.empty() )
        oss << "type_decls set";
    else
        oss << "no type_decls";
    oss << " }";
    return oss.str();
}

gint32 CStDataTypeDeclNode::ResolveUsingNs(
    void* pctx )
{
    auto pCtx = static_cast< CStParseContext* >(pctx );
    ScopePtr pScope =
        pCtx->m_oSymTab.GetCurrentScope();
    if( !pScope.IsEmpty() )
        pScope->PushUsingArr( m_vecUsings );
    gint32 ret = stc::ResolveUsingNs(
        pctx, ObjPtr( pScope ) );
    if( !pScope.IsEmpty() )
        pScope->PopUsingArr();
    return ret;
}

void CStAstNodeBase::SetHandle( HANDLE hObj )
{
    if( hObj == INVALID_HANDLE )
        m_hObj = NewHandle();
    else
        m_hObj = hObj;
}

// ========================================================================
// CStTypeDeclNode Implementation
// ========================================================================

CStTypeDeclNode& CStTypeDeclNode::operator=(
    const CStTypeDeclNode& rhs )
{
    m_pSymbol = rhs.m_pSymbol;

    m_oTypeRef = rhs.m_oTypeRef; 
    m_pTypeInit = rhs.m_pTypeInit;
    m_iTypeId = rhs.m_iTypeId;
    m_iDirectType = rhs.m_iDirectType;
    m_iRefRank = rhs.m_iRefRank;
    m_pTypeData = rhs.m_pTypeData;

    // the resolving state is deliberately not copied: this
    // node replaces an ambiguous node which only resolved the
    // type reference, and the concrete node still has to
    // resolve its own initializer, bounds, members, ...
    m_iState = tsUnresolved;

    // set the symbol's declare node to this one
    m_hDirectType = rhs.m_hDirectType;

    // node for type resolution
    m_pDtd = rhs.m_pDtd; 

    // overwriting sym's declnode as the last to
    // avoid releasing rhs unexpectedly.
    this->SetHandle( rhs.GetHandle() );
    if( m_pSymbol )
    {
        m_pSymbol->m_hDeclNode =
            this->GetHandle();
    }
    this->SetParent( rhs.GetParent() );
    return *this;
}

std::string CStTypeDeclNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "TypeRef{ ";
    if( m_oTypeRef.first.size() )
        oss << "type is derived from '"
            << m_oTypeRef.first << "'";
    else
        oss << "no type";
    oss << " }";
    return oss.str();
}

gint32 CStTypeDeclNode::BeginResolve()
{
    if( m_iState == tsInvalid )
        return -EINVAL;

    if( m_iState == tsInProgress )
    {
        // reentered while still resolving: a cyclic type
        // declaration such as 'a : ARRAY [1..2] OF a'
        m_iState = tsInvalid;
        return -EINVAL;
    }

    if( m_iState == tsDone )
        return 1;

    m_iState = tsInProgress;
    return 0;
}

void CStTypeDeclNode::EndResolve( gint32 ret )
{
    if( ret == 0 )
        m_iState = tsDone;
    else if( ret == -ENOENT )
        // a retryable failure must not look like a cycle
        m_iState = tsUnresolved;
    else
        m_iState = tsInvalid;
}

gint32 CStTypeDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iSymType ) 
{
    return ResolveOwnSymbol( pctx, iSymType );
}

gint32 CStTypeDeclNode::ResolveOwnSymbol(
    void* pctx, enumSymKind iSymType ) 
{
    if( IsSymbolResolved() )
        return 0;

    if( pctx == nullptr )
        return -EINVAL;

    gint32 ret = 0;
    do{
        stdstr strType = this->m_oTypeRef.first;
        auto pCtx = reinterpret_cast
            < CStParseContext* >( pctx );
        auto& ost = pCtx->m_oSymTab;
        std::vector< stdstr > vecComps =
            ost.BreakdownQualified( strType );

        auto pScope = ost.GetCurrentScope();
        SymPtr pSym;
        gint32 iType = -1;

        ObjPtr pDirectType;
        ret = ResolveTypeToDirectType(
            pCtx, vecComps, iSymType,
            pScope, pSym, iType, pDirectType );
        if( SUCCEEDED( ret ) &&
            !pDirectType.IsEmpty() )
        {
            CStAstNodeBase* pNode = pDirectType;
            m_hDirectType = pNode->GetHandle();
        }

        if( !pSym.IsEmpty() )
            this->m_oTypeRef.second = pSym;

        if( iType >= 0 )
            this->m_iDirectType = iType;

    }while( 0 );
    return ret;
}

void CStTypeDeclNode::ReplaceAmbiguousNode(
    CStTypeDeclNode* pAmbiguous )
{
    *this = *pAmbiguous;
    return;
}

bool CStTypeDeclNode::IsSymbolResolved() const
{
    if( m_iState == tsInProgress || m_iState == tsInvalid )
        return false;
    return ( m_iDirectType != -1 );
}

bool CStSimpleTypeDeclNode::IsSymbolResolved() const
{
    if( this->m_iDirectType == -1  )
        return false;
    if( m_pTypeInit.IsEmpty() &&
        m_pTypeData.IsEmpty() )
        return true;

    CStExprBase* pExpr = m_pTypeInit;
    bool bResolved = false;
    if( pExpr )
    {
        bResolved = pExpr->IsSymbolResolved();
        if( !bResolved )
            return false;
    }

    if( m_pTypeData.IsEmpty() )
        return true;

    pExpr = m_pTypeData;
    if( !pExpr )
        return true;
    return pExpr->IsSymbolResolved();
}

gint32 CStSimpleTypeDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iSymType ) 
{
    // guard the whole body: the base part resolves the type
    // reference, the part below resolves the initializer, and
    // both belong to this node's resolution
    auto iClsid = clsid( CStSimpleTypeDeclNode );
    BEGIN_CYCLIC_CHECK( iClsid );

    ret = ResolveOwnSymbol( pctx, iSymType );
    if( SUCCEEDED( ret ) )
    do{
        // the initializer and the extra type data are
        // expressions, not type references: iSymType is the
        // kind of this declaration and must not filter their
        // symbol lookups
        if( !m_pTypeInit.IsEmpty() )
        {
            CStExprBase* pExpr = m_pTypeInit;
            if( pExpr )
                ret = pExpr->ResolveSymbol(
                    pctx, symUnknown );
            if( ERROR( ret ) )
                break;
        }
        if( !m_pTypeData.IsEmpty() )
        {
            CStExprBase* pExpr = m_pTypeData;
            if( pExpr )
                ret = pExpr->ResolveSymbol(
                    pctx, symUnknown );
            if( ERROR( ret ) )
                break;
        }
    }while( 0 );

    END_CYCLIC_CHECK( iClsid );
    return ret;
}

namespace type_decl
{

gint32 BuildStSimpleTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;

    CParamList initInfo( ( IConfigDb* )pTypeInfo );

    ObjPtr pTypeInit;
    ObjPtr pTypeData;
    stdstr strType;
    gint32 iType = -1;

    gint32 ret = initInfo.GetIntProp(
        1, ( guint32& )iType );
    initInfo.GetStrProp( 0, strType );
    initInfo.GetObjPtr( propStTypeData, pTypeData );
    initInfo.GetObjPtr( propStTypeInit, pTypeInit );
    if( ERROR( ret ) )
        return -EINVAL;

    // a string type carries its length, so it is a string
    // type node of its own, as string_type_decl would build
    if( IsStringType( iType ) )
        return BuildStStringTypeNode(
            pTypeInfo, pTypeNode );

    if( IsDerivedType( iType ) &&
        pTypeInit.IsEmpty() )
    {
        ret = pTypeNode.NewObj(
            clsid( CStAmbiguousTypeDeclNode ) );
    }
    else
    {
        ret = pTypeNode.NewObj(
            clsid( CStSimpleTypeDeclNode ) );
    }

    RegStObj( pTypeNode );

    if( ERROR( ret ) )
        return ret;
    if( pTypeNode.IsEmpty() )
        return -ENOMEM;

    CStTypeDeclNode* ptd = pTypeNode;
    ptd->m_pTypeInit = pTypeInit;
    ptd->m_oTypeRef = { strType, nullptr };
    ptd->m_iTypeId = iType;

    if( !pTypeData.IsEmpty() )
        ptd->m_pTypeData = pTypeData;

    if( IsDirectType( iType ) )
        ptd->m_iDirectType = iType;

    return 0;
}

gint32 BuildStSubrangeTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;

    CParamList initInfo( ( IConfigDb* )pTypeInfo );

    ObjPtr pTypeInit;
    ObjPtr pTypeData;
    stdstr strBaseType;
    gint32 iBaseType = -1;

    gint32 ret = initInfo.GetIntProp(
        1, ( guint32& )iBaseType );
    initInfo.GetStrProp( 0, strBaseType );
    initInfo.GetObjPtr( propStTypeInit, pTypeInit );
    initInfo.GetObjPtr( propStTypeData, pTypeData );
    if( ERROR( ret ) )
        return -EINVAL;

    ret = pTypeNode.NewObj(
        clsid( CStSubrangeTypeDeclNode ) );
    if( ERROR( ret ) )
        return ret;
    if( pTypeNode.IsEmpty() )
        return -ENOMEM;

    RegStObj( pTypeNode );
    CStTypeDeclNode* ptd = pTypeNode;
    ptd->m_pTypeInit = pTypeInit;
    ptd->m_oTypeRef = { strBaseType, nullptr };
    ptd->m_iTypeId = iBaseType;

    if( !pTypeData.IsEmpty() )
        ptd->m_pTypeData = pTypeData;

    // an elementary base type needs no further lookup; a named
    // base type is resolved by ResolveSymbol()
    if( IsDirectType( iBaseType ) )
        ptd->m_iDirectType =
            stparser::RuleSubrange_type_decl;

    return 0;
}

gint32 BuildStEnumTypeNode( const ObjPtr& pTypeInfo,
    const char* szName, ObjPtr& pTypeNode )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;

    CParamList initInfo( ( IConfigDb* )pTypeInfo );

    ObjPtr pTypeInit;
    ObjPtr pTypeData;
    initInfo.GetObjPtr( propStTypeData, pTypeData );
    initInfo.GetObjPtr( propStTypeInit, pTypeInit );

    gint32 ret = pTypeNode.NewObj(
        clsid( CStEnumTypeDeclNode ) );
    if( ERROR( ret ) )
        return ret;
    if( pTypeNode.IsEmpty() )
        return -ENOMEM;

    RegStObj( pTypeNode );
    CStTypeDeclNode* ptd = pTypeNode;
    CStEnumValueRef* pRef = pTypeInit;

    if( !pTypeInit.IsEmpty() )
        ptd->m_pTypeInit = pTypeInit;

    if( pRef )
        pRef->m_hDeclNode = ptd->GetHandle();

    ptd->m_oTypeRef = {
        szName != nullptr ? szName : "", nullptr };
    ptd->m_iTypeId = stparser::RuleEnum_type_decl;

    if( IsDirectType( ptd->m_iTypeId ) )
        ptd->m_iDirectType = ptd->m_iTypeId;

    return 0;
}

gint32 BuildStNamedvalTypeNode( const ObjPtr& pTypeInfo,
    const char* szName, ObjPtr& pTypeNode )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;

    CParamList initInfo( ( IConfigDb* )pTypeInfo );

    ObjPtr pTypeInit;
    ObjPtr pTypeData;
    initInfo.GetObjPtr( propStTypeData, pTypeData );
    initInfo.GetObjPtr( propStTypeInit, pTypeInit );

    gint32 ret = pTypeNode.NewObj(
        clsid( CStNamedvalTypeDeclNode ) );
    if( ERROR( ret ) )
        return ret;
    if( pTypeNode.IsEmpty() )
        return -ENOMEM;

    CStTypeDeclNode* ptd = pTypeNode;
    ptd->m_pTypeInit = pTypeInit;
    ptd->m_oTypeRef = {
        szName != nullptr ? szName : "", nullptr };
    ptd->m_iTypeId = stparser::RuleNamedval_type_decl;

    if( IsDirectType( ptd->m_iTypeId ) )
        ptd->m_iDirectType = ptd->m_iTypeId;

    return 0;
}

gint32 BuildStArrayTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;
    gint32 ret = 0;

    do{
        CParamList initInfo( ( IConfigDb* )pTypeInfo );

        ObjPtr pTypeInit;
        ObjPtr pTypeData;
        stdstr strType;
        gint32 iType = -1;

        ret = initInfo.GetIntProp(
            1, ( guint32& )iType );
        initInfo.GetStrProp( 0, strType );
        initInfo.GetObjPtr( propStTypeInit, pTypeInit );
        initInfo.GetObjPtr( propStTypeData, pTypeData );
        if( ERROR( ret ) )
        {
            ret = -EINVAL;
            break;
        }

        // prop 1 is TOK_ARRAY for an inline 'ARRAY
        // [..] OF T', and RuleDerived_type_access for
        // a bare name of an existing array type, which
        // resolves to that type later
        if( IsDerivedType( iType ) &&
            pTypeInit.IsEmpty() )
        {
            ret = pTypeNode.NewObj(
                clsid( CStAmbiguousTypeDeclNode ) );
            if( ERROR( ret ) )
                break;
            CStTypeDeclNode* ptd1 = pTypeNode;
            ptd1->m_pTypeInit = pTypeInit;
            ptd1->m_oTypeRef = { strType, nullptr };
            ptd1->m_iTypeId = iType;
            RegStObj( pTypeNode );
            break;
        }

        // 'ARRAY [..] OF T': always an array node, whatever
        // the element type is
        ret = pTypeNode.NewObj(
            clsid( CStArrayTypeDeclNode ) );
        if( ERROR( ret ) )
            break;
        if( pTypeNode.IsEmpty() )
        {
            ret = -ENOMEM;
            break;
        }

        RegStObj( pTypeNode );
        CStArrayTypeDeclNode* ptd = pTypeNode;

        // explicit array declaration
        ObjPtr pElemObj;
        ret = initInfo.GetObjPtr(
            propStElemTypeInfo, pElemObj ); 
        if( ERROR( ret ) )
        {
            // TODO: emit unexpected error 
            ret = -EFAULT;
            break;
        }

        CParamList oElemCfg( ( IConfigDb* )pElemObj );
        oElemCfg.GetStrProp( 0, strType ); 
        oElemCfg.GetIntProp( 1, ( guint32& )iType );

        if( !pTypeData.IsEmpty() )
            ptd->m_pTypeData = pTypeData;

        if( !pTypeInit.IsEmpty() )
            ptd->m_pTypeInit = pTypeInit;

        // string type is always the element type
        ptd->m_oTypeRef = { strType, nullptr };

        ObjPtr pElemTypeData;
        oElemCfg.GetObjPtr(
            propStTypeData, pElemTypeData );

        if( IsDirectType( iType ) )
        {
            ptd->m_iTypeId = iType;
            ptd->m_iDirectType = iType;
            if( IsStringType( iType ) &&
                !pElemTypeData.IsEmpty() )
            {
                // a string element carries its length in a
                // type node of its own, so build that node
                // and make it the array's element type
                ObjPtr pElemNode;
                ret = BuildStStringTypeNode(
                    pElemTypeData, pElemNode );
                if( ERROR( ret ) )
                    break;
                CStAstNodeBase* past = pElemNode;
                ptd->m_hDirectType = past->GetHandle() ;
            }
        }
        else if( IsDerivedType( iType ) )
        {
            ptd->m_iTypeId = iType;
            // array definition is still unknown
            ptd->m_iDirectType = -1;
            // the resolving will happen later
            break;
        }
        else if( IsArrayType( iType ) )
        {
            ptd->m_iTypeId = iType;

            // array element type is still unknown
            ptd->m_iDirectType = -1;
        }
        else
        {
            // element is of a derived type
            // ptd->m_iTypeId = stparser::TOK_ARRAY;
            // leaving m_iDirectType -1 for the
            // resolving process
            UNREFERENCED( ptd->m_iDirectType );
        }

    }while( 0 );
    return ret;
}

gint32 BuildStStringTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;

    CParamList initInfo( ( IConfigDb* )pTypeInfo );

    ObjPtr pTypeData;
    stdstr strType;
    gint32 iType = -1;

    gint32 ret = initInfo.GetIntProp(
        1, ( guint32& )iType );
    initInfo.GetStrProp( 0, strType );
    initInfo.GetObjPtr( propStTypeData, pTypeData );
    if( ERROR( ret ) )
        return -EINVAL;

    if( !IsElementaryType( iType ) )
        return -EINVAL;

    ret = pTypeNode.NewObj(
        clsid( CStStringTypeDeclNode ) );
    if( ERROR( ret ) )
        return ret;
    if( pTypeNode.IsEmpty() )
        return -ENOMEM;

    RegStObj( pTypeNode );
    CStTypeDeclNode* ptd = pTypeNode;
    CParamList oTypeInit;
    ret = oTypeInit.CopyProp(
        propStTypeInit, pTypeInfo );
    if( SUCCEEDED( ret ) )
        ptd->m_pTypeInit = oTypeInit.GetCfg();

    ptd->m_oTypeRef = { strType, nullptr };
    ptd->m_iTypeId = iType;

    if( !pTypeData.IsEmpty() )
        ptd->m_pTypeData = pTypeData;

    ptd->m_iDirectType = iType;

    return 0;
}

gint32 BuildStRefTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;

    CParamList initInfo( ( IConfigDb* )pTypeInfo );

    ObjPtr pTypeInit;
    ObjPtr pTypeData;
    stdstr strType;
    gint32 iType = -1;

    gint32 ret = initInfo.GetIntProp(
        1, ( guint32& )iType );
    initInfo.GetStrProp( 0, strType );
    initInfo.GetObjPtr( propStTypeInit, pTypeInit );
    initInfo.GetObjPtr( propStTypeData, pTypeData );
    if( ERROR( ret ) )
        return -EINVAL;

    if( IsDerivedType( iType ) &&
        pTypeInit.IsEmpty() )
    {
        ret = pTypeNode.NewObj(
            clsid( CStAmbiguousTypeDeclNode ) );
    }
    else
    {
        ret = pTypeNode.NewObj(
            clsid( CStRefTypeDeclNode ) );
    }
    if( ERROR( ret ) )
        return ret;
    if( pTypeNode.IsEmpty() )
        return -ENOMEM;

    RegStObj( pTypeNode );

    CStTypeDeclNode* ptd = pTypeNode;
    if( !pTypeInit.IsEmpty() )
        ptd->m_pTypeInit = pTypeInit;

    ptd->m_oTypeRef = { strType, nullptr };
    ptd->m_iTypeId = iType;

    if( !pTypeData.IsEmpty() )
        ptd->m_pTypeData = pTypeData;

    if( IsDirectType( iType ) ||
        IsArrayType( iType ) )
        ptd->m_iDirectType = iType;

    // a referenced string keeps its length in a type
    // node of its own
    if( IsStringType( iType ) &&
        !pTypeData.IsEmpty() )
    {
        ObjPtr pElemNode;
        ret = BuildStStringTypeNode(
            pTypeData, pElemNode );
        if( ERROR( ret ) )
            return ret;
        CStAstNodeBase* past = pElemNode;
        ptd->m_hDirectType = past->GetHandle();
    }
    else if( IsArrayType( iType ) &&
        !pTypeData.IsEmpty() )
    {
        // for extended alternative 
        // ref_spec: TOK_REF_TO array_spec
        ObjPtr pElemNode;
        ret = BuildStArrayTypeNode(
            pTypeData, pElemNode );
        if( ERROR( ret ) )
            return ret;
        CStAstNodeBase* past = pElemNode;
        ptd->m_hDirectType = past->GetHandle();
    }

    if( !pTypeData.IsEmpty() )
    {
        CParamList oTypeData( pTypeData );
        gint32 iRank = 0;
        ret = oTypeData.GetIntProp(
            propStRefRank, ( guint32& )iRank );
        if( SUCCEEDED( ret ) )
            ptd->m_iRefRank = iRank;
    }

    return 0;
}

gint32 BuildStStructTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode, void* pctx )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() )
        return -EINVAL;

    CParamList initInfo( ( IConfigDb* )pTypeInfo );

    ObjPtr pTypeInit;
    ObjPtr pTypeData;
    stdstr strType;
    gint32 iType = -1;

    gint32 ret = initInfo.GetIntProp(
        1, ( guint32& )iType );
    initInfo.GetStrProp( 0, strType );
    initInfo.GetObjPtr( propStTypeInit, pTypeInit );
    initInfo.GetObjPtr( propStTypeData, pTypeData );
    if( ERROR( ret ) )
        return -EINVAL;

    if( IsDerivedType( iType ) &&
        pTypeInit.IsEmpty() )
    {
        // the name of an existing struct type: the node
        // resolves to that type later
        ret = pTypeNode.NewObj(
            clsid( CStAmbiguousTypeDeclNode ) );
        if( ERROR( ret ) )
            return ret;
        CStTypeDeclNode* ptd = pTypeNode;
        ptd->m_pTypeInit = pTypeInit;
        ptd->m_oTypeRef = { strType, nullptr };
        ptd->m_iTypeId = iType;
        RegStObj( pTypeNode );
        return 0;
    }

    ret = pTypeNode.NewObj(
        clsid( CStStructTypeDeclNode ) );
    if( ERROR( ret ) )
        return ret;
    if( pTypeNode.IsEmpty() )
        return -ENOMEM;

    RegStObj( pTypeNode );
    CStStructTypeDeclNode* pst = pTypeNode;
    pst->m_pTypeInit = pTypeInit;
    pst->m_oTypeRef = { strType, nullptr };
    pst->m_iTypeId = stparser::TOK_STRUCT;
    pst->m_iDirectType = stparser::TOK_STRUCT;

    if( pTypeData.IsEmpty() )
        return 0;   // an empty struct

    ObjVecPtr pvec( pTypeData );
    if( pvec.IsEmpty() )
        return 0;
    auto& vec = ( *pvec )();

    for( auto& pElem : vec )
    {
        if( pElem.IsEmpty() )
            continue;
        CParamList oElem( ( IConfigDb* )pElem );
        ObjPtr pMemberInfo;
        std::vector< stdstr > vecNames;

        // prop 0 is either a single name, or the name list
        // of a 'a, b : T' declaration from var_decl_init
        gint32 iPropType = -1;
        ret = ( ( IConfigDb* )pElem )->GetPropertyType(
            0, iPropType );
        if( ERROR( ret ) )
        {
            ret = -EINVAL;
            break;
        }
        if( iPropType == typeString )
        {
            stdstr strName;
            oElem.GetStrProp( 0, strName );
            if( !strName.empty() )
                vecNames.push_back( strName );
        }
        else
        {
            ObjPtr pObj;
            oElem.GetObjPtr( 0, pObj );
            StrVecPtr pvecNames( pObj );
            if( !pvecNames.IsEmpty() )
            {
                auto& vecVars = ( *pvecNames )();
                vecNames.insert( vecNames.end(),
                    vecVars.begin(), vecVars.end() );
            }
        }
        if( vecNames.empty() )
        {
            ret = -EINVAL;
            break;
        }

        oElem.GetObjPtr( propStTypeData, pMemberInfo );
        if( pMemberInfo.IsEmpty() )
        {
            ret = -EINVAL;
            break;
        }

        // a located member carries both the direct address and
        // the multibit part access, e.g.
        // 'head AT %IW0 .3 : INT'
        ObjPtr pDirectAddr;
        ObjPtr pMbaValue;
        oElem.GetObjPtr( propStDirectAddr, pDirectAddr );
        oElem.GetObjPtr( propStMbaValue, pMbaValue );

        ObjPtr pMemberType;
        ret = BuildStTypeNode(
            pMemberInfo, pMemberType, pctx );
        if( ERROR( ret ) )
            break;
        CStTypeDeclNode* ptd = pMemberType;
        if( ptd == nullptr )
        {
            ret = -EFAULT;
            break;
        }

        for( auto& strName : vecNames )
        {
            pst->m_vecMembers.emplace_back();
            auto& member = pst->m_vecMembers.back();
            member.m_strName = strName;
            member.m_hType = ptd->GetHandle();
            member.m_pDirectAddr = pDirectAddr;
            member.m_pMbaValue = pMbaValue;
        }
    }

    return ret;
}

gint32 BuildStTypeNode( const ObjPtr& pTypeInfo,
    ObjPtr& pTypeNode, void* pctx )
{
    pTypeNode.Clear();
    if( pTypeInfo.IsEmpty() || pctx == nullptr )
        return -EINVAL;

    gint32 ret = 0;
    gint32 iRank = 0;
    ObjPtr pTypeInit;
    do{
        gint32 iType = -1;
        stdstr strType;
        CParamList oInfo( ( IConfigDb* )pTypeInfo );

        ret = oInfo.GetIntProp(
            1, ( guint32& )iType );

        if( ERROR( ret ) )
        {
            ret = -EINVAL;
            break;
        }

        oInfo.GetStrProp( 0, strType );
        if( ERROR( ret ) )
        {
            ret = -EINVAL;
            break;
        }
        // a reference is marked by its rank in
        // the type data, and must be checked
        // before the referenced type's own kind
        ObjPtr pTypeData;
        oInfo.GetObjPtr( propStTypeData, pTypeData );

        oInfo.GetObjPtr(
            propStTypeInit, pTypeInit );
        if( !pTypeData.IsEmpty() )
        {
            CParamList oData(
                ( IConfigDb* )pTypeData );
            ret = oData.GetIntProp(
                propStRefRank, ( guint32& )iRank );
            if( SUCCEEDED( ret ) && iRank > 0 )
            {

                // the initializer is for the
                // reference of the 'type' but not
                // the 'type'
                oInfo.RemoveProperty(
                    propStTypeInit );
            }
        }

        // an in-place declaration of a named type
        // shares the declared type's node, so an
        // alias of an array or a struct keeps its
        // identity for the code generator
        if( IsDerivedType( iType ) )
        {
            ObjPtr pTarget;
            // the bare name may be a data
            // type, an FB, a class or an
            // interface instance type
            ret = ResolveInplaceTypeRef(
                pctx, strType, pTarget,
                symVarTypeMask );

            if( SUCCEEDED( ret ) )
            {
                pTypeNode = pTarget;
                break;
            }
            // a permanent error, not a
            // forward reference
            if( ret != -ENOENT )
                break;

            if( !pTarget.IsEmpty() &&
                pTypeData.IsEmpty() &&
                pTypeInit.IsEmpty() &&
                iRank == 0 )
            {
                // an ambiguous node, without
                // initializer, or ref_to
                ret = 0;
                pTypeNode = pTarget;
                break;
            }

            ret = 0;
            pTypeNode.NewObj(
                clsid( CStAmbiguousTypeDeclNode ) );
            CStTypeDeclNode* ptd = pTypeNode;
            ptd->m_oTypeRef = { strType, nullptr };
            ptd->m_iTypeId = iType;

            RegStObj( pTypeNode );

            if( !pTypeData.IsEmpty() )
                ptd->m_pTypeData = pTypeData;

            if( iRank == 0 &&
                !pTypeInit.IsEmpty() )
                ptd->m_pTypeInit = pTypeInit;

            auto pCtx = reinterpret_cast
                < CStParseContext* >( pctx );
            pCtx->m_oSymTab.AddUnsolved(
                pTypeNode, ResolveTypeDecl,
                nullptr );
            break;
        }

        // an inline array is marked by TOK_ARRAY
        // in prop 1; a bare array type name goes
        // through simple_type_access instead, see
        // BuildStArrayTypeNode
        if( IsArrayType( iType ) )
        {
            ret = BuildStArrayTypeNode(
                pTypeInfo, pTypeNode );
            break;
        }

        if( iType == stparser::TOK_STRUCT )
        {
            ret = BuildStStructTypeNode(
                pTypeInfo, pTypeNode, pctx );
            break;
        }

        if( IsStringType( iType ) )
        {
            ret = BuildStStringTypeNode(
                pTypeInfo, pTypeNode );
            break;
        }

        // a subrange spec carries its CStSubrangeNode
        // in the type data; an elementary name alone
        // has no other marker
        if( !pTypeData.IsEmpty() &&
            pTypeData->GetClsid() ==
                clsid( CStSubrangeNode ) )
        {
            ret = BuildStSubrangeTypeNode(
                pTypeInfo, pTypeNode );
            break;
        }


        ret = BuildStSimpleTypeNode(
            pTypeInfo, pTypeNode );
        if( SUCCEEDED( ret ) && pctx != nullptr &&
            !pTypeNode.IsEmpty() &&
            pTypeNode->GetClsid() ==
                clsid( CStAmbiguousTypeDeclNode ) )
        {
            // a forward reference: retry once the
            // remaining declarations are in the symbol
            // table
            auto pCtx = reinterpret_cast
                < CStParseContext* >( pctx );
            pCtx->m_oSymTab.AddUnsolved(
                pTypeNode, ResolveTypeDecl,
                nullptr );
        }
    }while( 0 );

    if( SUCCEEDED( ret ) && iRank > 0 )
    {
        CStTypeDeclNode* pNode = pTypeNode;
        pNode->m_iRefRank = iRank;
        pNode->m_pTypeInit = pTypeInit;
    }
    return ret;
}

}  // namespace type_decl

namespace var_decl
{

/**
 * @brief Append one descriptor to a descriptor list
 *
 * The list is an ObjVecPtr of var_decl descriptors.
 * When pList is empty, a new vector is created.  Used
 * by the declaration blocks to collect their per-line
 * results.
 */
void AppendStDecl( ObjPtr& pList, const ObjPtr& pDecl )
{
    if( pDecl.IsEmpty() )
        return;

    ObjVecPtr pOut( pList );
    if( pOut.IsEmpty() )
    {
        ObjVecPtr pNew( true );
        pList = pNew;
        pOut = pNew;
    }
    ( *pOut )().push_back( pDecl );
}

gint32 BuildStVarDecls(
    void* pctx, const ObjPtr& pDeclList,
    CStVarDeclNode::enumVarCategory eCategory,
    bool bConstant, bool bRetain,
    bool bNonRetain, enumVarAccessType eAccess,
    std::vector< ObjPtr >& vecOut,
    CStAstNodeBase* pOwner )
{
    if( pctx == nullptr )
        return -EINVAL;
    if( pDeclList.IsEmpty() )
        return 0;

    ObjVecPtr pvec( pDeclList );
    if( pvec.IsEmpty() )
        return -EINVAL;

    auto pCtx = reinterpret_cast
        < CStParseContext* >( pctx );
    auto& ost = pCtx->m_oSymTab;

    for( auto& pSpec : ( *pvec )() )
    {
        if( pSpec.IsEmpty() )
            continue;
        CParamList oSpec( ( IConfigDb* )pSpec );

        ObjPtr pObjNames;
        ObjPtr pTypeInfo;
        ObjPtr pAddr;
        oSpec.GetObjPtr( 0, pObjNames );
        oSpec.GetObjPtr( propStTypeData, pTypeInfo );
        oSpec.GetObjPtr( propStDirectAddr, pAddr );
        if( pObjNames.IsEmpty() ||
            pTypeInfo.IsEmpty() )
            continue;

        StrVecPtr pNames( pObjNames );
        if( pNames.IsEmpty() )
            continue;

        CParamList oTypeInfo( ( IConfigDb* )pTypeInfo );
        stdstr strTypeName;
        gint32 iType = -1;
        oTypeInfo.GetStrProp( 0, strTypeName );
        oTypeInfo.GetIntProp( 1, ( guint32& )iType );

        // the initializer belongs to the variable; a
        // string spec keeps its initial text in the
        // type info, so only an object is taken here
        ObjPtr pInit;
        gint32 iPropType = -1;
        if( SUCCEEDED( ( ( IConfigDb* )pTypeInfo )->
            GetPropertyType(
            propStTypeInit, iPropType ) ) &&
            iPropType == typeObj )
            oTypeInfo.GetObjPtr(
                propStTypeInit, pInit );

        antlr4::Token* pStart = nullptr;
        antlr4::Token* pStop = nullptr;
        oSpec.GetIntPtr( 4, ( guint32*& )pStart );
        oSpec.GetIntPtr( 5, ( guint32*& )pStop );

        // build the type once; pass the parse context
        // so a named type resolves now and a forward
        // reference is queued for a retry
        ObjPtr pTypeNode;
        gint32 ret = 0;
        if( iType ==
            stparser::RuleDerived_type_access )
        {
            // the initializer is the variable's, so
            // the named type can still be shared
            ObjPtr pTarget;
            ret = type_decl::ResolveInplaceTypeRef(
                pctx, strTypeName, pTarget,
                symVarTypeMask );
            if( SUCCEEDED( ret ) &&
                !pTarget.IsEmpty() )
                pTypeNode = pTarget;
            else
                ret = type_decl::BuildStTypeNode(
                    pTypeInfo, pTypeNode, pctx );
        }
        else
        {
            ret = type_decl::BuildStTypeNode(
                pTypeInfo, pTypeNode, pctx );
        }
        if( ERROR( ret ) )
        {
            pCtx->LogError( pStart,
                "Invalid type in variable "
                "declaration(%d).", ret );
            continue;
        }

        // resolve a type that is not concrete yet,
        // e.g. an inline array whose element is a
        // named type or an FB, so member access and
        // the subscript chain work.  A forward
        // reference stays unresolved for a retry.
        CStTypeDeclNode* ptdType = pTypeNode;
        if( ptdType != nullptr &&
            !ptdType->IsSymbolResolved() )
        {
            ret = ptdType->ResolveSymbol(
                pctx, symVarTypeMask );
            if( ret == -ENOENT )
                ret = 0;   // forward reference, retried later
            else if( ERROR( ret ) )
            {
                pCtx->LogError( pStart,
                    "Invalid type in variable "
                    "declaration(%d).", ret );
                continue;
            }
        }

        for( auto& strName : ( *pNames )() )
        {
            ObjPtr pVar;
            pVar.NewObj( clsid( CStVarDeclNode ) );
            RegStObj( pVar );
            auto pv = ( CStVarDeclNode* )pVar;
            pv->m_strName = strName;
            pv->m_vecNames = ( *pNames )();
            pv->m_hType = ptdType->GetHandle();
            pv->m_pInitialValue = pInit;
            pv->m_eCategory = eCategory;
            if( bConstant )
                pv->m_eQualifier =
                    CStVarDeclNode::vqConstant;
            else if( bRetain )
                pv->m_eQualifier =
                    CStVarDeclNode::vqRetain;
            else if( bNonRetain )
                pv->m_eQualifier =
                    CStVarDeclNode::vqNonRetain;
            pv->m_bConstant = bConstant;
            pv->m_eAccess = eAccess;

            if( !pAddr.IsEmpty() )
            {
                auto pda = ( CStDirectAddressNode* )
                    ( CStAstNodeBase* )pAddr;
                pv->m_pDirectAddr = pAddr;
                pv->m_bAtDirectAddress = true;
                pv->m_strDirectAddress =
                    pda->m_strAddress;
            }

            SymPtr pSym;
            ret = ost.Declare( strName,
                symVariable, pVar, pSym,
                strTypeName, eCategory );
            if( ERROR( ret ) )
            {
                pCtx->LogError( pStart,
                    "Error: '%s' already defined",
                    strName.c_str() );
                continue;
            }
            pSym->SetTokens( pStart, pStop );
            pv->m_pSymbol = pSym;
            if( pOwner != nullptr )
                pv->SetParent( pOwner );
            vecOut.push_back( pVar );
        }
    }
    return 0;
}

gint32 BuildStVarDeclsForCurrentPou( void* pctx,
    const ObjPtr& pDeclList,
    CStVarDeclNode::enumVarCategory eCategory,
    bool bConstant, bool bRetain, bool bNonRetain,
    enumVarAccessType eAccess )
{
    if( pctx == nullptr || pDeclList.IsEmpty() )
        return -EINVAL;

    gint32 ret = 0;
    do{
        auto pCtx = reinterpret_cast
            < CStParseContext* >( pctx );
        auto& ost = pCtx->m_oSymTab;
        auto pScope = ost.GetCurrentScope();
        if( pScope.IsEmpty() ||
            pScope->m_pSymbol.IsEmpty() )
            break;

        CStSymbol* pSym = pScope->m_pSymbol;
        if( pSym == nullptr ||
            pSym->m_hDeclNode == INVALID_HANDLE )
        {
            ret = -EFAULT;
            break;
        }

        /* only the function block declaration is built
        // today; program/function/method nodes will
        // join here later
        if( pSym->m_pDeclNode->GetClsid() !=
            clsid( CStFunctionBlockDecl ) && 
            pSym->m_pDeclNode->GetClsid() !=
            clsid( CStMethodDecl ) )
            break;
        */
        CStPouDeclNode* pfb =
            GetStObj( pSym->m_hDeclNode );
        if( pfb == nullptr )
        {
            ret = -EFAULT;
            break;
        }

        std::vector< ObjPtr >* pvecOut = nullptr;
        switch( eCategory )
        {
        case CStVarDeclNode::vcInput:
            {
                pvecOut = &pfb->m_vecInputVars;
                break;
            }
        case CStVarDeclNode::vcOutput:
            {
                pvecOut = &pfb->m_vecOutputVars;
                break;
            }
        case CStVarDeclNode::vcInOut:
            {
                pvecOut = &pfb->m_vecInOutVars;
                break;
            }
        case CStVarDeclNode::vcLocal:
            {
                pvecOut = &pfb->m_vecLocalVars;
                break;
            }
        case CStVarDeclNode::vcTemp:
            {
                pvecOut = &pfb->m_vecTempVars;
                break;
            }
        case CStVarDeclNode::vcAccess:
            {
                CStProgramDecl* p =
                    GetStObj( pSym->m_hDeclNode );
                if( p )
                {
                    pvecOut = &p->m_vecAccessVars;
                    break;
                }
                // fall through
            }
        default:
            {
                pvecOut = &pfb->m_vecVariables;
                break;
            }
        }

        if( pvecOut == nullptr )
        {
            ret = -EFAULT;
            break;
        }

        size_t nStart = pvecOut->size();
        gint32 ret = BuildStVarDecls( pctx, pDeclList,
            eCategory, bConstant, bRetain, bNonRetain,
            eAccess, *pvecOut, ( CStAstNodeBase* )pfb );

        if( ERROR( ret ) )
            break;

        if( pvecOut != &pfb->m_vecVariables )
        {
            size_t i = nStart;
            for( ; i < pvecOut->size(); i++ )
                pfb->m_vecVariables.push_back(
                    ( *pvecOut )[ i ] );
        }
    }while( 0 );
    return ret;
}

gint32 BuildStExternalVars( void* pctx,
    const ObjPtr& pDeclList, bool bConstant )
{
    if( pctx == nullptr || pDeclList.IsEmpty() )
        return 0;

    ObjVecPtr pvec( pDeclList );
    if( pvec.IsEmpty() )
        return -EINVAL;

    auto pCtx = reinterpret_cast
        < CStParseContext* >( pctx );
    auto& ost = pCtx->m_oSymTab;
    auto pScope = ost.GetCurrentScope();

    if( pScope.IsEmpty() ||
        pScope->m_pSymbol.IsEmpty() )
        return 0;

    CStSymbol* pPouSym = pScope->m_pSymbol;
    if( pPouSym->m_hDeclNode == INVALID_HANDLE )
        return 0;

    // only the function block declaration is built
    // today
    auto pDeclNode =
        GetStObj( pPouSym->m_hDeclNode );

    if( !pDeclNode.IsEmpty() && 
        pDeclNode->GetClsid() !=
        clsid( CStFunctionBlockDecl ) )
        return 0;

    CStFunctionBlockDecl* pPou = pDeclNode;

    // an external name is resolved in the scope that
    // contains the POU, not in the POU scope: it
    // refers to a global
    CStScope* pOuter = pPouSym->m_pScope;
    if( pOuter == nullptr )
        pOuter = ost.GetCurrentScope();

    for( auto& pSpec : ( *pvec )() )
    {
        if( pSpec.IsEmpty() )
            continue;
        CParamList oSpec( ( IConfigDb* )pSpec );

        ObjPtr pObjNames;
        ObjPtr pTypeInfo;
        oSpec.GetObjPtr( 0, pObjNames );
        oSpec.GetObjPtr( propStTypeData, pTypeInfo );
        if( pObjNames.IsEmpty() || pTypeInfo.IsEmpty() )
            continue;

        StrVecPtr pNames( pObjNames );
        if( pNames.IsEmpty() || ( *pNames )().empty() )
            continue;

        antlr4::Token* pStart = nullptr;
        antlr4::Token* pStop = nullptr;
        oSpec.GetIntPtr( 4, ( guint32*& )pStart );
        oSpec.GetIntPtr( 5, ( guint32*& )pStop );

        for( auto& strName : ( *pNames )() )
        {
            // an external declaration names an
            // existing global
            std::vector< stdstr > vecComps =
                ost.BreakdownQualified( strName );
            SymPtr pGlobal;
            gint32 iOffset = -1;
            gint32 ret = ResolveSymbolicRef( pCtx,
                vecComps, pGlobal, iOffset, pOuter,
                symVariable );
            if( ERROR( ret ) || pGlobal.IsEmpty() )
            {
                // forward declaration or include
                // order: retry
                pCtx->LogWarning( pStart,
                    "Unresolved external variable: '%s'",
                    strName.c_str() );
                continue;
            }
            if( pGlobal->m_eKind != symVariable )
            {
                pCtx->LogError( pStart,
                    "External variable '%s' is not a variable.",
                    strName.c_str() );
                continue;
            }

            CStVarDeclNode* pGlobalVar =
                GetStObj( pGlobal->m_hDeclNode );
            if( pGlobalVar == nullptr )
            {
                pCtx->LogWarning( pStart,
                    "Unresolved external variable: '%s'",
                    strName.c_str() );
                continue;
            }

            if( pGlobalVar->m_eCategory !=
                CStVarDeclNode::vcGlobal )
            {
                pCtx->LogError( pStart,
                    "External variable '%s' is not a"
                    "globval variable.",
                    strName.c_str() );
                continue;
            }
            // build the declared type and check it
            // against the global's type when both are
            // concrete
            ObjPtr pDeclType;
            ret = type_decl::BuildStTypeNode(
                pTypeInfo, pDeclType, pctx );
            if( ERROR( ret ) )
            {
                pCtx->LogError( pStart,
                    "Invalid external type for '%s'(%d).",
                    strName.c_str(), ret );
                continue;
            }
            CStTypeDeclNode* pdt = pDeclType;
            if( pdt != nullptr && !pdt->IsSymbolResolved() )
            {
                ret = pdt->ResolveSymbol(
                    pctx, symVarTypeMask );
                if( ERROR( ret ) && ret != -ENOENT )
                {
                    pCtx->LogError( pStart,
                        "Invalid external type for '%s'(%d).",
                        strName.c_str(), ret );
                    continue;
                }
            }

            CStTypeDeclNode* pGlobalType =
                GetStObj( pGlobalVar->m_hType );

            if( pdt != nullptr && pGlobalType != nullptr &&
                pdt->IsSymbolResolved() &&
                pGlobalType->IsSymbolResolved() &&
                pdt->m_iDirectType !=
                    pGlobalType->m_iDirectType )
            {
                pCtx->LogError( pStart,
                    "External variable '%s' type mismatch.",
                    strName.c_str() );
                continue;
            }

            // skip a duplicate declaration of the same
            // global
            bool bDup = false;
            for( auto& pCur : pPou->m_vecExternalVars )
            {
                CStVarDeclNode* pv = pCur;
                if( pv != nullptr &&
                    pv->m_strName == strName )
                {
                    bDup = true;
                    break;
                }
            }
            if( bDup )
                continue;

            ObjPtr pExt;
            pExt.NewObj( clsid( CStVarDeclNode ) );
            auto pe = ( CStVarDeclNode* )pExt;
            pe->m_strName = strName;
            pe->m_vecNames.push_back( strName );
            if( pGlobalVar->m_hType != INVALID_HANDLE )
                pe->m_hType = pGlobalVar->m_hType;
            else
                pe->m_hType = pdt->GetHandle();
            pe->m_eCategory = CStVarDeclNode::vcExternal;
            pe->m_bExternal = true;
            pe->m_bConstant = bConstant;
            if( bConstant )
                pe->m_eQualifier =
                    CStVarDeclNode::vqConstant;
            pe->SetParent( ( CStAstNodeBase* )pPou );
            pPou->m_vecExternalVars.push_back( pExt );
        }
    }
    return 0;
}

}  // namespace var_decl

std::string CStTypeDefinitionBlockNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "TypeDefinitionBlock{ "
        << m_vecTypeDecls.size()
        << " declarations }";
    return oss.str();
}

// ========================================================================
// CStLValueNode Implementation
// ========================================================================

std::string CStLValueNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "LValue";
    if( !m_pExpression.IsEmpty() )
    {
        CStAstNodeBase* pBase = dynamic_cast< CStAstNodeBase* >(
            ( CObjBase* )m_pExpression );
        if( pBase )
            oss << "{" << pBase->GetNodeInfo() << "}";
    }
    return oss.str();
}

// ========================================================================
// CStLValueExtNode Implementation
// ========================================================================

std::string CStLValueExtNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "LValueExt";
    if( !m_pExpression.IsEmpty() )
    {
        CStAstNodeBase* pBase = dynamic_cast< CStAstNodeBase* >(
            ( CObjBase* )m_pExpression );
        if( pBase )
            oss << "{" << pBase->GetNodeInfo() << "}";
    }
    return oss.str();
}

// ========================================================================
// CStInstancePathNode Implementation
// ========================================================================

std::string CStInstancePathNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "InstancePath{ " << GetDottedName() << ", ";
    if( !m_pExpression.IsEmpty() )
        oss << "expr set";
    else
        oss << "no expr";
    oss << " }";
    return oss.str();
}

// ========================================================================
// CStFullExpressionNode Implementation
// ========================================================================

std::string CStExpressionNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "FullExpr{ ";
    if( !m_pSubExpr.IsEmpty() )
        oss << "expr set";
    else
        oss << "no expr";
    oss << " }";
    return oss.str();
}

std::string CStExpressionNode::GetSignature() const
{
    CStExprBase* pInner = m_pSubExpr;
    if( pInner != nullptr )
        return pInner->GetSignature();
    return std::string();
}

bool CStExpressionNode::IsSymbolResolved() const
{
    if( m_pSubExpr.IsEmpty() )
        return false;
    ObjPtr pCurExpr = m_pSubExpr;
    if( true )
    {
        CStUnaryExpr* pue;
        CStBinaryExpr* pbe;
        CStPrimaryExprNode* ppe;
        pue = pCurExpr;
        if( pue )
            return pue->IsSymbolResolved();

        pbe = pCurExpr;
        if( pbe )
            return pbe->IsSymbolResolved();

        ppe = pCurExpr;
        if( ppe )
            return ppe->IsSymbolResolved();
    }
    return false;
}

bool CStUnaryExpr::IsSymbolResolved() const
{
    if( m_pOperand.IsEmpty() )
        return false;
    ObjPtr pCurExpr = m_pOperand;
    if( true )
    {
        CStUnaryExpr* pue;
        CStBinaryExpr* pbe;
        CStPrimaryExprNode* ppe;
        pue = pCurExpr;
        if( pue )
            return pue->IsSymbolResolved();

        pbe = pCurExpr;
        if( pbe )
            return pbe->IsSymbolResolved();

        ppe = pCurExpr;
        if( ppe )
            return ppe->IsSymbolResolved();
    }
    return false;
}

bool CStBinaryExpr::IsSymbolResolved() const
{
    if( m_pLeft.IsEmpty() || m_pRight.IsEmpty() )
        return false;
    ObjPtr pCurExpr = m_pLeft;
    do{
        bool ret;
        CStUnaryExpr* pue;
        CStBinaryExpr* pbe;
        CStPrimaryExprNode* ppe;
        pue = pCurExpr;
        if( pue )
        {
            ret = pue->IsSymbolResolved();
            if( !ret )
                return ret;
            if( m_pRight->GetObjId() ==
                pCurExpr->GetObjId() )
                break;
            pCurExpr = m_pRight;
            continue;
        }
        pbe = pCurExpr;
        if( pbe )
        {
            ret = pbe->IsSymbolResolved();
            if( !ret )
                return ret;
            if( m_pRight->GetObjId() ==
                pCurExpr->GetObjId() )
                break;
            pCurExpr = m_pRight;
            continue;
        }

        ppe = pCurExpr;
        if( ppe )
        {
            ret = ppe->IsSymbolResolved();
            if( !ret )
                return ret;
            if( m_pRight->GetObjId() ==
                pCurExpr->GetObjId() )
                break;
            pCurExpr = m_pRight;
            continue;
        }
        break;
    }while( 1 );
    return false;
}


gint32 CStUnaryExpr::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    if( m_pOperand.IsEmpty() )
        return ERROR_FALSE;
    if( true )
    {
        CStUnaryExpr* pue;
        CStBinaryExpr* pbe;
        CStPrimaryExprNode* ppe;
        pue = m_pOperand;
        if( pue )
            return pue->ResolveSymbol(
                pctx, iKind);

        pbe = m_pOperand;
        if( pbe )
            return pbe->ResolveSymbol(
                pctx, iKind);

        ppe = m_pOperand;
        if( ppe )
            return ppe->ResolveSymbol(
                pctx, iKind);
    }
    return false;
}

gint32 CStBinaryExpr::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    if( m_pLeft.IsEmpty() || m_pRight.IsEmpty() )
        return false;
    ObjPtr pCurExpr = m_pLeft;
    do{
        bool ret;
        CStUnaryExpr* pue;
        CStBinaryExpr* pbe;
        CStPrimaryExprNode* ppe;
        pue = pCurExpr;
        if( pue )
        {
            ret = pue->ResolveSymbol(
                pctx, iKind );
            if( !ret )
                return ret;
            if( m_pRight->GetObjId() ==
                pCurExpr->GetObjId() )
                break;
            pCurExpr = m_pRight;
            continue;
        }
        pbe = pCurExpr;
        if( pbe )
        {
            ret = pbe->ResolveSymbol(
                pctx, iKind );
            if( !ret )
                return ret;
            if( m_pRight->GetObjId() ==
                pCurExpr->GetObjId() )
                break;
            pCurExpr = m_pRight;
            continue;
        }

        ppe = pCurExpr;
        if( ppe )
        {
            ret = ppe->ResolveSymbol(
                pctx, iKind );
            if( !ret )
                return ret;
            if( m_pRight->GetObjId() ==
                pCurExpr->GetObjId() )
                break;
            pCurExpr = m_pRight;
            continue;
        }
        break;
    }while( 1 );
    return false;
}

gint32 CStExpressionNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    if( m_pSubExpr.IsEmpty() )
        return ERROR_FALSE;

    ObjPtr pCurExpr = m_pSubExpr;
    if( true )
    {
        CStUnaryExpr* pue;
        CStBinaryExpr* pbe;
        CStPrimaryExprNode* ppe;
        pue = pCurExpr;
        if( pue )
            return pue->ResolveSymbol(
                pctx, symUnknown);

        pbe = pCurExpr;
        if( pbe )
            return pbe->ResolveSymbol(
                pctx, symUnknown);

        ppe = pCurExpr;
        if( ppe )
            return ppe->ResolveSymbol(
                pctx, symUnknown);
    }
    return false;
}
// ========================================================================
// CStSubrangeNode Implementation
// ========================================================================

bool CStSubrangeNode::IsSymbolResolved() const
{ 
    if( m_pStart.IsEmpty() && m_pEnd.IsEmpty() )
        return true;

    CStExpressionNode* pExprS = m_pStart;
    CStExpressionNode* pExprE = m_pEnd;
    if( pExprS )
        if( !pExprS->IsSymbolResolved() )
            return false;
    if( pExprE )
        if( !pExprE->IsSymbolResolved() )
            return false;
    return true;
}

gint32 CStSubrangeNode::ResolveSymbol(
        void* pctx, enumSymKind iKind )
{
    if( m_pStart.IsEmpty() && m_pEnd.IsEmpty() )
        return 0;

    gint32 ret = 0;
    CStExpressionNode* pExprS = m_pStart;
    CStExpressionNode* pExprE = m_pEnd;
    if( pExprS )
    {
        ret = pExprS->ResolveSymbol(
            pctx, iKind );
        if( ERROR( ret ) )
            return ret;
    }
    if( pExprE )
    {
        ret = pExprE->ResolveSymbol(
            pctx, iKind );
        if( ERROR( ret ) )
            return ret;
    }
    return ret;
}

std::string CStSubrangeNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "Subrange{ ";
    if( !m_pStart.IsEmpty() )
        oss << "expr";
    else
        oss << "none";
    oss << "..";
    if( !m_pEnd.IsEmpty() )
        oss << "expr";
    else
        oss << "none";
    oss << " }";
    return oss.str();
}

// ========================================================================
// CStSubrangeListNode Implementation
// ========================================================================

bool CStSubrangeListNode::IsSymbolResolved() const
{
    if( m_iDimCount > 0 )
        return true;

    if( m_vecRanges.empty() )
        return true;

    for( auto& elem : m_vecRanges )
    {
        auto pSubRange = ( CStSubrangeNode* )elem;
        if( !pSubRange )
            continue;
        if( !pSubRange->IsSymbolResolved() )
            return false;
    }
    return true;
}

gint32 CStSubrangeListNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ 
    if( m_iDimCount > 0 )
        return 0;

    if( m_vecRanges.empty() )
        return 0;

    gint32 ret = 0;
    for( auto& elem : m_vecRanges )
    {
        auto pSubRange = ( CStSubrangeNode* )elem;
        if( !pSubRange )
            continue;
        ret = pSubRange->ResolveSymbol(
            pctx, iKind );
        if( ERROR( ret ) )
            return ret;
    }
    return ret;
}

std::string CStSubrangeListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "SubrangeList{ dims: " << m_vecRanges.size() << " }";
    return oss.str();
}

// Helpers shared by the array initializer nodes. An initial
// value can be an expression, a nested array initializer, a
// repeated element, or a struct initializer.
namespace array_init
{

static bool IsStInitValueResolved( const ObjPtr& pVal )
{
    if( pVal.IsEmpty() )
        return true;

    gint32 iClsid = pVal->GetClsid();
    if( iClsid == clsid( CStArrayInitNode ) )
    {
        CStArrayInitNode* pai = pVal;
        return ( pai != nullptr && pai->IsSymbolResolved() );
    }
    if( iClsid == clsid( CStArrayRepeatNode ) )
    {
        CStArrayRepeatNode* par = pVal;
        return ( par != nullptr && par->IsSymbolResolved() );
    }
    if( iClsid == clsid( CStStructInitNode ) )
    {
        // TODO: struct initializer resolution
        return true;
    }

    CStExprBase* pExpr = pVal;
    if( pExpr != nullptr )
        return pExpr->IsSymbolResolved();
    return true;
}

static gint32 ResolveStInitValue(
    void* pctx, enumSymKind iKind,
    const ObjPtr& pVal )
{
    if( pVal.IsEmpty() )
        return 0;

    gint32 iClsid = pVal->GetClsid();
    if( iClsid == clsid( CStArrayInitNode ) )
    {
        CStArrayInitNode* pai = pVal;
        if( pai != nullptr )
            return pai->ResolveSymbol( pctx, iKind );
        return 0;
    }
    if( iClsid == clsid( CStArrayRepeatNode ) )
    {
        CStArrayRepeatNode* par = pVal;
        if( par != nullptr )
            return par->ResolveSymbol( pctx, iKind );
        return 0;
    }
    if( iClsid == clsid( CStStructInitNode ) )
    {
        // TODO: struct initializer resolution
        return 0;
    }

    CStExprBase* pExpr = pVal;
    if( pExpr != nullptr )
        return pExpr->ResolveSymbol( pctx, iKind );
    return 0;
}

}  // namespace array_init

bool CStArrayTypeDeclNode::IsSymbolResolved() const
{
    // never report a node that is being resolved,
    // or one that turned out to be cyclic, as
    // resolved
    if( m_iState == tsInProgress ||
        m_iState == tsInvalid )
        return false;

    // m_iDirectType is the element type: an
    // elementary type for 'ARRAY OF INT', or the
    // marker/direct type of a named or POU
    // element ('ARRAY OF MyStruct', 'ARRAY OF
    // MyFB').  -1 means the element reference is
    // still unresolved.
    if( m_iDirectType == -1 )
        return false;

    // the dimension bound expressions
    if( !m_pTypeData.IsEmpty() )
    {
        CStSubrangeListNode* psrl = m_pTypeData;
        if( psrl == nullptr ||
            !psrl->IsSymbolResolved() )
            return false;
    }

    // the initializer
    if( !m_pTypeInit.IsEmpty() )
    {
        CStArrayInitNode* pai = m_pTypeInit;
        if( pai != nullptr &&
            !pai->IsSymbolResolved() )
            return false;
    }

    if( !IsElementaryType( m_iDirectType ) )
    {
        if( m_hDirectType == INVALID_HANDLE )
            return false;
        CStTypeDeclNode* pdt =
            GetStObj(m_hDirectType );
        if( !pdt )
            return false;
        if( pdt->GetClsid() ==
            clsid( CStArrayTypeDeclNode ) )
        {
            // the element may point back at this
            // node; rely on its recorded state
            // instead of recursing
            if( pdt->GetTypeState() != tsDone )
                return false;
        }
        else if( !pdt->IsSymbolResolved() )
            return false;
    }

    return true;
}

gint32 CStArrayTypeDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    // the state guard turns a cyclic element
    // type, such as 'a : ARRAY [1..2] OF a', into
    // a permanent error instead of an endless
    // recursion

    if( IsDerivedType( this->m_iTypeId ) &&
        IsArrayType( this->m_iDirectType ) )
    {
        // a derived type of array
        auto pObj = GetStObj( m_hDirectType );
        CStArrayTypeDeclNode* ptd = pObj;
        if( ptd == nullptr )
            return -ENOENT;
        return ptd->ResolveSymbol( pctx, iKind );
    }

    auto iClsid = clsid( CStArrayTypeDeclNode );
    BEGIN_CYCLIC_CHECK( iClsid );
    // resolve the element type: m_oTypeRef.first
    // names either an elementary type or another
    // named type
    ret = 0;
    do{
        stdstr strType = this->m_oTypeRef.first;
        auto pCtx = reinterpret_cast
            < CStParseContext* >( pctx );
        auto& ost = pCtx->m_oSymTab;
        std::vector< stdstr > vecComps =
            ost.BreakdownQualified( strType );

        auto pScope = ost.GetCurrentScope();
        SymPtr pSym;
        gint32 iType = -1;

        pSym = this->m_oTypeRef.second;
        // an elementary element type, including a
        // string, is already recorded at build
        // time and has no name to look up
        if( !IsElementaryType( m_iDirectType ) &&
            ( pSym.IsEmpty() ||
            this->m_iDirectType == -1 ) )
        {
            ObjPtr pDirectType;
            pSym.Clear();
            ret = ResolveTypeToDirectType(
                pCtx, vecComps, iKind, pScope,
                pSym, iType, pDirectType );

            if( ERROR( ret ) )
                break;

            if( SUCCEEDED( ret ) &&
                !pDirectType.IsEmpty() )
            {
                CStAstNodeBase* past = pDirectType;
                m_hDirectType = past->GetHandle();
            }

            if( !pSym.IsEmpty() )
                this->m_oTypeRef.second = pSym;

            if( iType >= 0 )
                this->m_iDirectType = iType;

            if( m_hDirectType == INVALID_HANDLE )
            {
                ret = -EINVAL;
                break;
            }
        }

        CStTypeDeclNode* pType =
            GetStObj( m_hDirectType );
        if( pType )
        {
            // a shared, already complete type (a named struct or
            // an FB) must not be re-entered: resolving it again
            // would mark it invalid.  Only incomplete nodes need
            // a resolving attempt.
            if( !pType->IsSymbolResolved() )
            {
                ret = pType->ResolveSymbol(
                    pctx, iKind );
                if( ERROR( ret ) )
                    break;
            }
        }
        else
        {
            // TODO: emit unexpected error
            ret = -EFAULT;
            break;
        }

        CStTypeDeclNode* pElemType = m_pElemType;
        if( pElemType )
        {
            if( pElemType->IsSymbolResolved() )
                ret = 0;
            else
                ret = pElemType->ResolveSymbol(
                    pctx, iKind );
            if( ERROR( ret ) )
                break;
        }

        if( !m_pTypeData.IsEmpty() )
        {
            CStSubrangeListNode* psrl = m_pTypeData;
            if( psrl != nullptr )
            {
                // array bounds are expressions
                ret = psrl->ResolveSymbol(
                    pctx, symUnknown );
                if( ERROR( ret ) )
                    break;
            }
        }

        if( !m_pTypeInit.IsEmpty() )
        {
            CStArrayInitNode* pai = m_pTypeInit;
            if( pai != nullptr )
            {
                // the initializer is an expression
                ret = pai->ResolveSymbol(
                    pctx, symUnknown );
                if( ERROR( ret ) )
                    break;
            }
        }

    }while( 0 );

    END_CYCLIC_CHECK( iClsid );
    return ret;
}

void CStArrayTypeDeclNode::ReplaceAmbiguousNode(
    CStTypeDeclNode* pAmbiguous )
{
    if( pAmbiguous == nullptr )
        return;

    auto& rhs = *pAmbiguous;
    m_pSymbol = rhs.m_pSymbol;

    m_oTypeRef = rhs.m_oTypeRef; 
    m_pTypeInit = rhs.m_pTypeInit;
    m_iTypeId = stparser::RuleDerived_type_access;
    m_iDirectType = stparser::TOK_ARRAY;

    m_iRefRank = rhs.m_iRefRank;
    m_iState = tsUnresolved;

    m_hDirectType = rhs.m_hDirectType;

    // node for type resolution
    m_pDtd = rhs.m_pDtd; 

    // overwriting sym's declnode as the last to
    // avoid releasing rhs unexpectedly.
    this->SetHandle( rhs.GetHandle() );
    m_pSymbol->m_hDeclNode = this->GetHandle();
    this->SetParent( rhs.GetParent() );
}

bool CStRefTypeDeclNode::IsSymbolResolved() const
{
    if( IsDirectType( m_iTypeId ) ||
        IsArrayType( m_iTypeId ) )
        return true;

    bool bRet = false;
    do{
        if( IsDerivedType( m_iTypeId ) )
        {
            auto& ost = GetParseContext()->m_oSymTab;
            std::vector< stdstr > vecComps =
                ost.BreakdownQualified( m_oTypeRef.first );
            if( vecComps.empty() )
                break;
            constexpr auto iKind = ( enumSymKind ) (
                symDataType | symFunctionBlock |
                symClass | symInterface );
            gint32 ret = ResolveTypeRef( pCtx,
                vecComps, iKind, pScope, pBase );
            if( ERROR( ret ) )
            {
                bRet = false;
                break;
            }
            bRet = true;
        }
    }while( 0 );
    return bRet;
}

void CStRefTypeDeclNode::ReplaceAmbiguousNode(
    CStTypeDeclNode* pAmbiguous )
{
    if( pAmbiguous == nullptr )
        return;

    auto& rhs = *pAmbiguous;
    m_pSymbol = rhs.m_pSymbol;

    m_oTypeRef = rhs.m_oTypeRef; 
    m_pTypeInit = rhs.m_pTypeInit;
    m_iTypeId = stparser::RuleDerived_type_access;
    m_iDirectType = rhs.m_iDirectType;

    m_iRefRank = rhs.m_iRefRank;
    m_iState = tsUnresolved;

    m_hDirectType = rhs.m_hDirectType;

    // node for type resolution
    m_pDtd = rhs.m_pDtd; 

    // overwriting sym's declnode as the last to
    // avoid releasing rhs unexpectedly.
    this->SetHandle( rhs.GetHandle() );
    m_pSymbol->m_hDeclNode = this->GetHandle();
    this->SetParent( rhs.GetParent() );
}

gint32 CStStructTypeDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    // the state guard also catches a struct that contains
    // itself by value, e.g. 's : STRUCT x : s; END_STRUCT',
    // and a mutual struct cycle
    auto iClsid = clsid( CStStructTypeDeclNode );
    BEGIN_CYCLIC_CHECK( iClsid );

    do{
        for( auto& member : m_vecMembers )
        {
            CStTypeDeclNode* ptd =
                GetStObj( member.m_hType );
            if( ptd == nullptr )
            {
                ret = -ENOENT;
                break;
            }
            // a shared, already complete type (a named struct or
            // an FB) must not be re-entered: resolving it again
            // would mark it invalid.  Only incomplete nodes need
            // a resolving attempt.
            if( ptd->IsSymbolResolved() )
                ret = 0;
            else
                ret = ptd->ResolveSymbol( pctx, iKind );
            if( ERROR( ret ) )
                break;

            // a member that resolves back to this struct by
            // value is a cyclic declaration. A reference to
            // this struct, e.g. 'r : REF_TO s', adds no
            // inline storage and is legal
            if( IsRefType( ptd ) )
                continue;

            CStTypeDeclNode* pDirect =
                GetStObj( ptd->m_hDirectType );
            if( pDirect == nullptr )
            {
                ret = -EFAULT;
                break;
            }
            if( pDirect == ( CStTypeDeclNode* )this )
            {
                ret = -EINVAL;   // cyclic struct declaration
                break;
            }
        }
    }while( 0 );

    END_CYCLIC_CHECK( iClsid );
    return ret;
}

gint32 CStStructTypeDeclNode::LookupMember(
    CStParseContext* pCtx,
    const stdstr& strName, ObjPtr& pType )
{
    ( void )pCtx;
    for( const auto& member : m_vecMembers )
    {
        if( member.m_strName != strName )
            continue;
        pType = GetStObj( member.m_hType );
        // the member is declared, but its type
        // node is not built yet: let the caller
        // retry
        return pType.IsEmpty() ? -ENOENT : 0;
    }
    // members of a declared struct are fixed;
    // retrying will never make the name appear
    return -EINVAL;
}

namespace
{

// a POU member must be a variable; return its declared type
// rather than the declaration node
gint32 GetPouMemberType(
    const SymPtr& pMember, ObjPtr& pType )
{
    pType.Clear();
    if( pMember.IsEmpty() )
        return -EINVAL;

    // methods/properties use another path
    if( pMember->m_eKind != symVariable )
        return -EINVAL;   
    CStVarDeclNode* pv =
        GetStObj( pMember->m_hDeclNode );
    if( pv == nullptr ||
        pv->m_hType == INVALID_HANDLE )
        return -ENOENT;

    // a member reached through an instance is part of the FB's
    // interface: only input, output and inout variables are
    // visible.  Local, temp and stat variables are private to
    // the unit and are reached inside it by their bare name,
    // THIS or SUPER.  An external variable is not a member at
    // all: its declared (possibly qualified) name refers to a
    // global variable, and it is accessed by that name, never
    // through an instance.
    switch( pv->m_eCategory )
    {
    case CStVarDeclNode::vcInput:
    case CStVarDeclNode::vcOutput:
    case CStVarDeclNode::vcLocal:
    case CStVarDeclNode::vcInOut:
        break;
    default:
        return -EINVAL;
    }

    pType = GetStObj( pv->m_hType );
    return 0;
}

// resolve m_strExtends once and cache the base node
gint32 ResolvePouBaseType(
    CStParseContext* pCtx,
    CStPouDeclNode* pfb )
{
    if( pfb->m_hBaseType != INVALID_HANDLE )
        return 0;
    if( pfb->m_strExtends.empty() )
        return 0;

    auto& ost = pCtx->m_oSymTab;
    std::vector< stdstr > vecComps =
        ost.BreakdownQualified( pfb->m_strExtends );
    if( vecComps.empty() )
        return -EINVAL;

    // the base type is visible where the FB is declared
    CStScope* pScope = nullptr;
    if( pfb->m_pSymbol != nullptr )
        pScope = pfb->m_pSymbol->m_pScope;
    if( pScope == nullptr )
        pScope = ost.GetCurrentScope();

    SymPtr pBase;
    constexpr auto iKind = ( enumSymKind ) (
        symFunctionBlock | symClass | symInterface );
    gint32 ret = ResolveTypeRef( pCtx,
        vecComps, iKind, pScope, pBase );
    if( ERROR( ret ) )
        return ret;

    if( pBase.IsEmpty() ||
        pBase->m_hDeclNode == INVALID_HANDLE )
        return -ENOENT;

    auto pNode = GetStObj( pBase->m_hDeclNode );
    if( pfb->GetClsid() !=
        pNode->GetClsid() )
    {
        // the type to extend does not match that of
        // the pfb's
        return -EINVAL;
    }
    pfb->m_hBaseType = pBase->m_hDeclNode;
    return 0;
}

gint32 LookupClassMember(
    CStParseContext* pCtx,
    CStTypeDeclNode* pType,
    const stdstr& strName,
    ObjPtr& pMemberType,
    std::set< CStTypeDeclNode* >& visited )
{
    if( pType == nullptr )
        return -ENOENT;
    if( !visited.insert( pType ).second )
        return -ELOOP;   // an EXTENDS cycle

    if( pType->GetClsid() ==
        clsid( CStFunctionBlockDecl ) ||
        pType->GetClsid() ==
        clsid( CStClassDecl )  )
    {
        auto pfb = ( CStClassDecl* )pType;

        // 1. the FB's own members
        if( pfb->m_pSymbol != nullptr &&
            pfb->m_pSymbol->m_pDefScope != nullptr )
        {
            SymPtr pMember = pfb->m_pSymbol->
                m_pDefScope->LookupLocal( strName );
            if( !pMember.IsEmpty() )
                return GetPouMemberType(
                    pMember, pMemberType );
        }

        // 2. the EXTENDS chain: the derived member shadows
        // the base one, so this search runs second
        if( !pfb->m_strExtends.empty() )
        {
            gint32 ret = ResolvePouBaseType( pCtx, pfb );
            if( ERROR( ret ) )
                return ret;
            if( pfb->m_hBaseType != INVALID_HANDLE )
            {
                CStTypeDeclNode* ptd = GetStObj(
                    pfb->m_hBaseType );
                ret = LookupClassMember( pCtx,
                    ptd, strName, pMemberType, visited );
                // -EINVAL means the base is complete and
                // has no such member; keep looking
                if( ret == 0 || ret == -ENOENT )
                    return ret;
                if( ret != -EINVAL )
                    return ret;
            }
        }
    }

    return -EINVAL;
}

gint32 LookupIfMember(
    CStParseContext* pCtx,
    CStTypeDeclNode* pType,
    const stdstr& strName,
    ObjPtr& pMemberType,
    std::set< CStTypeDeclNode* >& visited )
{
    if( pType == nullptr )
        return -ENOENT;
    if( !visited.insert( pType ).second )
        return -ELOOP;   // an EXTENDS cycle

    gint32 ret = 0;
    do{
        auto pfb = ( CStInterfaceDecl* )pType;

        // 1. the interface's own members
        if( pfb->m_pSymbol != nullptr &&
            pfb->m_pSymbol->m_pDefScope != nullptr )
        {
            SymPtr pMember = pfb->m_pSymbol->
                m_pDefScope->LookupLocal( strName );
            if( !pMember.IsEmpty() )
            {
                if( pMember->m_eKind != symProperty )
                {
                    ret = -ENOENT;
                    break;
                }
                CStPouDeclNode* pm =
                    GetStObj( pMember->m_hDeclNode );
                if( pm && pm->m_pReturnType.IsEmpty() )
                {
                    ret = -EFAULT;
                    break;
                }
                else if( pm )
                {
                    pMemberType = pm->m_pReturnType;
                    return 0;
                }
                else
                {
                    return -EFAULT;
                }
            }
        }

        // 2. the extended interfaces
        auto& ost = pCtx->m_oSymTab;

        CStScope* pScope = nullptr;
        if( pfb->m_pSymbol != nullptr )
            pScope = pfb->m_pSymbol->m_pScope;
        if( pScope == nullptr )
            pScope = ost.GetCurrentScope();

        for( auto& elem : pfb->m_mapExtends )
        {
            SymPtr pIfSym;
            auto& strIf = elem.first;
            CStInterfaceDecl* pIf;
            if( !elem.second.IsEmpty() )
            {
                std::vector< stdstr > vecComps =
                    ost.BreakdownQualified( strIf );
                if( vecComps.empty() )
                    continue;
                gint32 ret = ResolveTypeRef(
                    pCtx, vecComps, symInterface,
                    pScope, pIfSym );
                if( ERROR( ret ) || pIfSym.IsEmpty() ||
                    pIfSym->m_pDefScope == nullptr )
                    return -ENOENT;   // interface not built yet
                pIf = GetStObj( pIfSym->m_hDeclNode );
                if( pIf != nullptr )
                    elem.second = pIf;
            }
            else
            {
                auto pIf = ( CStInterfaceDecl* )
                    elem.second;
                pIfSym = SymPtr( pIf->m_pSymbol );
            }

            ret = LookupIfMember( pCtx,
                elem.second, strName, pMemberType,
                visited );
            if( SUCCEEDED( ret ) )
                return ret;

            return -ENOENT;
        }
    }while( 0 );
    return -EINVAL;
}

} // namespace

bool CStVarDeclNode::IsSymbolResolved() const
{ return false; }

gint32 CStVarDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ return ERROR_NOT_IMPL; }

bool CStPouDeclNode::IsSymbolResolved() const
{
    bool bRet = true;
    do{
        for( auto& elem : m_vecExternalVars )
        {
            CStVarDeclNode* pVar = elem;
            if( pVar == nullptr )
                continue;
            if( !pVar->IsSymbolResolved() ) 
            {
                bRet = false;
                break;
            }
        }
        if( !bRet )
            break;

        if( !m_pReturnType.IsEmpty() )
        {
            CStTypeDeclNode* pt = m_pReturnType;
            if( pt != nullptr &&
                !pt->IsSymbolResolved() )
            {
                bRet = false;
                break;
            }
        }
        
        for( auto& elem : m_vecVariables )
        {
            CStVarDeclNode* p = elem;
            if( p == nullptr )
                continue;
            
            if( p != nullptr &&
                !p->IsSymbolResolved() )
            {
                bRet = false;
                break;
            }
        }
        if( !bRet )
            break;

        CStStmtListNode* pStmtList = m_pStmtList;
        if( pStmtList )
            bRet = pStmtList->IsSymbolResolved();
        if( !bRet )
            break;

    }while( 0 );
    return bRet;
}

gint32 CStPouDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ return ERROR_NOT_IMPL; }

gint32 CStClassDecl::LookupMember(
    CStParseContext* pCtx,
    const stdstr& strName,
    ObjPtr& pMemberType )
{
    pMemberType.Clear();
    if( pCtx == nullptr )
        return -EINVAL;
    std::set< CStTypeDeclNode* > visited;
    return LookupClassMember(
        pCtx, this, strName,
        pMemberType, visited );
}

bool CStClassDecl::IsSymbolResolved() const
{
    // the class declaration is usable once its symbol and
    // POU scope are linked; base and member types are
    // resolved on demand by LookupMember.  A node that
    // is being resolved or turned out cyclic is never
    // reported as resolved.
    bool bret = false;
    do{
        if( m_iState == tsInProgress ||
            m_iState == tsInvalid )
            break;

        if( m_pSymbol == nullptr ||
            m_pSymbol->m_pDefScope == nullptr )
            break;

        if( !m_strExtends.empty() &&
            m_hBaseType == INVALID_HANDLE ) 
            break;

        CStPouDeclNode* pBase = 
            GetStObj( m_hBaseType );
        if( pBase == nullptr )
            break;

        if( !pBase->IsSymbolResolved() )
            break;

        bool bResolved = true;
        for( auto& elem : m_mapImplements )
        {
            if( elem.second == nullptr )
            {
                bResolved = false;
                break;
            }
            CStPouDeclNode* pIf = elem.second;
            if( pIf == nullptr )
            {
                bResolved = false;
                break;
            }
            if( !pIf->IsSymbolResolved() )
            {
                bResolved = false;
                break;
            }
        }
        if( !bResolved )
            break;

        for( auto& elem : m_vecLocalVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }
        if( !bResolved )
            break;

        for( auto& elem : m_vecTempVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }
        if( !bResolved )
            break;

        for( auto& elem : m_vecExternalVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }
        if( !bResolved )
            break;

        for( auto& elem : m_vecMethods )
        {
            CStPouDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }

        if( !bResolved )
            break;

        for( auto& elem : m_vecProperties )
        {
            CStPouDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }
        if( !bResolved )
            break;

    }while( 0 );
    return bret;
}

gint32 CStClassDecl::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    auto iClsid = clsid( CStClassDecl );
    BEGIN_CYCLIC_CHECK( iClsid );

    std::vector< gint32 > vecErrors;
    auto pCtx = reinterpret_cast
        < CStParseContext* >( pctx);
    auto& ost = pCtx->m_oSymTab;
    do{
        if( m_pSymbol == nullptr ||
            m_pSymbol->m_pDefScope == nullptr )
            break;

        if( !m_strExtends.empty() &&
            m_hBaseType == INVALID_HANDLE ) 
            break;

        CStPouDeclNode* pBase =
            GetStObj( m_hBaseType );
        if( pBase == nullptr )
            break;

        gint32 iRet = pBase->ResolveSymbol(
            pctx, iKind );
        if( ERROR( iRet ) )
            vecErrors.push_back( iRet );

        auto pScope = ost.GetCurrentScope();
        for( auto& elem : m_mapImplements )
        {
            if( elem.second == nullptr )
            {
                std::vector< stdstr > vecComps =
                    ost.BreakdownQualified( elem.first );
                if( vecComps.empty() )
                    continue;
                SymPtr pIfSym;
                gint32 ret = ResolveTypeRef(
                    pCtx, vecComps, symInterface,
                    pScope, pIfSym );
                if( ERROR( ret ) || pIfSym.IsEmpty() ||
                    pIfSym->m_pDefScope == nullptr )
                {
                    vecErrors.push_back( -ENOENT );
                    continue;
                }
                CStInterfaceDecl* pIf =
                    GetStObj( pIfSym->m_hDeclNode );
                if( pIf == nullptr )
                {
                    vecErrors.push_back( -EFAULT );
                    continue;
                }
                else
                {
                    elem.second = pIf;
                }
            }
            if( elem.second != nullptr )
            {
                auto pIf = elem.second;
                iRet = pIf->ResolveSymbol(
                    pctx, iKind );
                if( ERROR( iRet ) )
                    vecErrors.push_back( iRet );
            }
        }

        for( auto& elem : m_vecLocalVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
        }

        for( auto& elem : m_vecTempVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
        }

        for( auto& elem : m_vecExternalVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
        }

        for( auto& elem : m_vecMethods )
        {
            CStPouDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            auto& pSym = pvar->m_pSymbol;
            if( pSym->m_pDefScope == nullptr )
            {
                ret = -EFAULT;
                pCtx->LogError( pSym->m_pStart,
                    "Error, method %s's "
                    "scope is null",
                    pSym->m_strName.c_str() );
                continue;
            }
            ost.PushScope( pSym->m_pScope );
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
            ost.PopScope();
        }

        for( auto& elem : m_vecProperties )
        {
            CStPouDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            auto& pSym = pvar->m_pSymbol;
            if( pSym->m_pDefScope == nullptr )
            {
                ret = -EFAULT;
                pCtx->LogError( pSym->m_pStart,
                    "Error, property %s's "
                    "scope is null",
                    pSym->m_strName.c_str() );
                continue;
            }
            ost.PushScope( pSym->m_pScope );
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
            ost.PopScope();
        }

    }while( 0 );
    if( vecErrors.empty() )
        ret = 0;
    else 
    {
        ret = -ENOENT;
        for( auto i : vecErrors )
        {
            if( i != -ENOENT )
            {
                ret = i;
                break;
            }
        }
    }
    END_CYCLIC_CHECK( iClsid );
    return ret;
}

bool CStFunctionBlockDecl::IsSymbolResolved() const
{
    if( !super::IsSymbolResolved() )
        return false;
    bool bResolved = true;
    do{
        for( auto& elem : m_vecInputVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }
        if( !bResolved )
            break;

        for( auto& elem : m_vecOutputVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }
        if( !bResolved )
            break;

        for( auto& elem : m_vecInOutVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            bResolved = pvar->IsSymbolResolved();
            if( !bResolved )
                break;
        }
        if( !bResolved )
            break;

        CStStmtListNode* pStmtList = m_pStmtList;
        if( pStmtList != nullptr )
            bResolved = pStmtList->IsSymbolResolved();
        if( !bResolved )
            break;

    }while( 0 );

    return bResolved;
}

gint32 CStFunctionBlockDecl::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    auto iClsid = 
        clsid( CStFunctionBlockDecl );

    BEGIN_CYCLIC_CHECK( iClsid );

    ret = super::ResolveSymbol(
        pctx, iKind );
    if( ERROR( ret ) && ret != -ENOENT )
        return ret;

    std::vector< gint32 > vecErrors;
    do{
        gint32 iRet = 0;
        for( auto& elem : m_vecInputVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
        }

        for( auto& elem : m_vecOutputVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
        }

        for( auto& elem : m_vecInOutVars )
        {
            CStVarDeclNode* pvar = elem;
            if( pvar == nullptr )
                continue;
            iRet = pvar->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
        }

        CStStmtListNode* pStmtList = m_pStmtList;
        if( pStmtList != nullptr )
        {
            iRet = pStmtList->ResolveSymbol(
                pctx, iKind );
            if( ERROR( iRet ) )
                vecErrors.push_back( iRet );
        }
    }while( 0 );
    if( vecErrors.empty() )
        ret = 0;
    else 
    {
        ret = -ENOENT;
        for( auto i : vecErrors )
        {
            if( i != -ENOENT )
            {
                ret = i;
                break;
            }
        }
    }
    END_CYCLIC_CHECK( iClsid );
    return ret;
}

bool CStPropertyDecl::IsSymbolResolved() const
{ return false; }

gint32 CStPropertyDecl::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ return ERROR_NOT_IMPL; }

bool CStPropertyDecl::IsGetter() const
{
    return m_iTypeId ==
        stparser::TOK_PROPERTY_GET;
}

bool CStMethodDecl::IsSymbolResolved() const
{ return false; }

gint32 CStMethodDecl::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ return ERROR_NOT_IMPL; }

bool CStPropertyPrototype::IsSymbolResolved() const
{ return false; }

gint32 CStPropertyPrototype::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ return ERROR_NOT_IMPL; }

bool CStPropertyPrototype::IsGetter() const
{
    return m_iTypeId ==
        stparser::TOK_PROPERTY_GET;
}

bool CStMethodPrototype::IsSymbolResolved() const
{ return false; }

gint32 CStMethodPrototype::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ return ERROR_NOT_IMPL; }


bool CStInterfaceDecl::IsSymbolResolved() const
{ return false; }

gint32 CStInterfaceDecl::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{ return ERROR_NOT_IMPL; }

gint32 CStInterfaceDecl::LookupMember(
    CStParseContext* pCtx,
    const stdstr& strName,
    ObjPtr& pMemberType )
{
    pMemberType.Clear();
    if( pCtx == nullptr )
        return -EINVAL;
    std::set< CStTypeDeclNode* > visited;
    return LookupIfMember(
        pCtx, this, strName,
        pMemberType, visited );
}

bool CStSubrangeTypeDeclNode::IsSymbolResolved() const
{
    if( m_iDirectType != stparser::RuleSubrange_type_decl )
        return false;

    if( !m_pTypeData.IsEmpty() )
    {
        CStSubrangeNode* psr = m_pTypeData;
        if( psr == nullptr || !psr->IsSymbolResolved() )
            return false;
    }

    if( !m_pTypeInit.IsEmpty() )
    {
        CStExprBase* pExpr = m_pTypeInit;
        if( pExpr != nullptr && !pExpr->IsSymbolResolved() )
            return false;
    }

    return true;
}

gint32 CStSubrangeTypeDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    auto iClsid = 
        clsid( CStSubrangeTypeDeclNode );
    BEGIN_CYCLIC_CHECK( iClsid );

    do{
        // a named (derived) base type must be
        // resolved first; an elementary base is
        // already recorded at parse time
        if( m_iDirectType !=
            stparser::RuleSubrange_type_decl )
        {
            ret = ResolveOwnSymbol( pctx, iKind );
            if( ERROR( ret ) )
                break;
        }

        if( !m_pTypeData.IsEmpty() )
        {
            CStSubrangeNode* psr = m_pTypeData;
            if( psr != nullptr )
            {
                // the bounds are expressions
                ret = psr->ResolveSymbol(
                    pctx, symUnknown );
                if( ERROR( ret ) )
                    break;
            }
        }

        if( !m_pTypeInit.IsEmpty() )
        {
            CStExprBase* pExpr = m_pTypeInit;
            if( pExpr != nullptr )
            {
                // the initializer is an
                // expression
                ret = pExpr->ResolveSymbol(
                    pctx, symUnknown );
                if( ERROR( ret ) )
                    break;
            }
        }

        // the subrange type is a type of its own,
        // not an alias of its base type
        m_iDirectType =
            stparser::RuleSubrange_type_decl;

    }while( 0 );

    END_CYCLIC_CHECK( iClsid );
    return ret;
}

// ========================================================================
// CStStmtListNode Implementation
// ========================================================================

std::string CStStmtListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "StmtList{ stmts: " << m_vecStatements.size() << " }";
    return oss.str();
}

bool CStStmtListNode::IsSymbolResolved() const
{
    for( auto& elem : m_vecStatements )
    {
        CStStmtNode* pstmt = elem;
        if( !pstmt->IsSymbolResolved() )
            return false;
    }
    return true;
}

gint32 CStStmtListNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    gint32 ret = 0;
    for( auto& elem : m_vecStatements )
    {
        gint32 iRet = 0;
        CStStmtNode* pstmt = elem;
        iRet = pstmt->ResolveSymbol( pctx, iKind );
        if( ERROR( iRet ) )
            ret = iRet;
    }
    return ret;
}
// ========================================================================
// CStIfBranchListNode Implementation
// ========================================================================

std::string CStIfBranchListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "IfBranchList{ branches: " << m_vecBranches.size() << " }";
    return oss.str();
}

// ========================================================================
// CStCallExpr Implementation
// ========================================================================

std::string CStCallExpr::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "CallExpr{ positional: " << m_vecArgs.size()
        << ", named: " << m_vecNamedArgs.size() << " }";
    return oss.str();
}

// ========================================================================
// CStArgListNode Implementation
// ========================================================================

std::string CStArgListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "ArgList{ positional: " << m_vecArgs.size()
        << ", named: " << m_vecNamed.size() << " }";
    return oss.str();
}

// ========================================================================
// CStArrayInitNode Implementation
// ========================================================================

std::string CStArrayInitNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "ArrayInit{ values: " << m_vecValues.size() << " }";
    return oss.str();
}

bool CStArrayInitNode::IsSymbolResolved() const
{
    for( const auto& pVal : m_vecValues )
    {
        if( !array_init::IsStInitValueResolved( pVal ) )
            return false;
    }
    return true;
}

gint32 CStArrayInitNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    for( const auto& pVal : m_vecValues )
    {
        gint32 ret = array_init::ResolveStInitValue(
            pctx, iKind, pVal );
        if( ERROR( ret ) )
            return ret;
    }
    return 0;
}

// ========================================================================
// CStStructInitNode Implementation
// ========================================================================

std::string CStStructInitNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "StructInit{ members: " << m_vecElemInits.size() << " }";
    return oss.str();
}

// ========================================================================
// CStIdentifierListNode Implementation
// ========================================================================

std::string CStIdentifierListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "IdentifierList{ " << JoinStrings( m_vecIdentifiers, ", " ) << " }";
    return oss.str();
}

std::string CStVarDeclListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "VarDeclList{ decls: " << m_vecVarDecls.size() << " }";
    return oss.str();
}

std::string CStVarConfigListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "VarConfigList{ configs: " << m_vecConfigs.size() << " }";
    return oss.str();
}

std::string CStProgConfigListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "ProgConfigList{ progs: " << m_vecProgs.size() << " }";
    return oss.str();
}

std::string CStProgConfigNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "ProgConfig{ name: " << m_strProgName << ", params: " << m_vecParams.size() << " }";
    return oss.str();
}

std::string CStSymbolicVariableRef::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "SymbolicVar{ this: " << ( m_bThis ? "yes" : "no" )
        << ", super: " << ( m_bSuper ? "yes" : "no" ) << " }";
    return oss.str();
}

bool CStSymbolicVariableRef::IsSymbolResolved() const
{
    if( m_bNull || m_bConstant )
        return true;

    if( m_hDeclNode == INVALID_HANDLE )
        return false;

    // the declaration itself must be resolved
    CStSymbolDeclNode* pDecl =
        GetStObj( m_hDeclNode );

    if( pDecl != nullptr &&
        !pDecl->IsSymbolResolved() )
        return false;
    // TODO: CStVarDeclNode does not expose
    // IsSymbolResolved() yet; check its type and
    // initializer here once it does.

    // every element of the access chain must be
    // resolved too
    for( const auto& pElem : m_vecMultiElemChain )
    {
        if( pElem.IsEmpty() )
            continue;

        if( pElem->GetClsid() ==
            clsid( CStMemberAccessExpr ) )
        {
            CStMemberAccessExpr* pMember = pElem;
            if( pMember != nullptr &&
                !pMember->IsSymbolResolved() )
                return false;
            // TODO: the member's resulting type
            // is not determined yet; validate the
            // next chain element against it once
            // type resolution is available.
            continue;
        }

        // a subscript group is a CStlObjVector
        // holding the index expressions
        CStSubscriptList* paae = pElem;
        if( paae != nullptr )
        {
            for( const auto& pIndex : paae->m_vecIndices )
            {
                if( pIndex.IsEmpty() )
                    continue;
                CStExprBase* pExpr = pIndex;
                if( pExpr != nullptr &&
                    !pExpr->IsSymbolResolved() )
                    return false;
            }
            // TODO: the indexed element's type is
            // not determined yet.
            continue;
        }

        // TODO: unknown multi-element item; keep
        // it unresolved until its type can be
        // determined
        return false;
    }

    return true;
}

gint32 CStSymbolicVariableRef::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    return primary_expr::ResolveStSymbolicVariableRef(
        reinterpret_cast< CStParseContext* >( pctx ),
        this, symUnknown );
}

bool CStMemberAccessExpr::IsSymbolResolved() const
{
    if( m_hDeclNode == INVALID_HANDLE )
        return false;

    CStSymbolDeclNode* pDecl =
        GetStObj( m_hDeclNode );

    if( pDecl != nullptr &&
        !pDecl->IsSymbolResolved() )
        return false;

    // TODO: verify the member against the object's type once
    // member lookup is implemented
    return true;
}

gint32 CStMemberAccessExpr::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    // TODO: resolve the member in the object's type
    ( void )pctx;
    ( void )iKind;
    if( m_hDeclNode == INVALID_HANDLE )
        return -ENOENT;
    return 0;
}

bool CStInvocationExpr::IsSymbolResolved() const
{
    return false;
}
gint32 CStInvocationExpr::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    return ERROR_NOT_IMPL;
}
std::string CStFbTaskNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "FbTask{ carets: " << m_iCaretCount << " }";
    return oss.str();
}

std::string CStProgCnxnNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "ProgCnxn{}";
    return oss.str();
}

std::string CStProgConfElemNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "ProgConfElem{ type: " << ( m_eType == elemFbTask ? "fb_task" : "prog_cnxn" ) << " }";
    return oss.str();
}

std::string CStMethodDeclListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "MethodList{ methods: " << m_vecMethods.size() << " }";
    return oss.str();
}

std::string CStCaseBranchListNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "CaseBranchList{ branches: " << m_vecBranches.size() << " }";
    return oss.str();
}

std::string CStDirectAddressNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "DirectAddr{ " << m_strAddress;
    switch( m_eAddrType )
    {
        case datRpcf:
            oss << ", rpcf";
            break;
        case datPeripheral:
            oss << ", peripheral";
            break;
        case datPeripheralOffset:
            oss << ", peripheral+offset";
            break;
        default:
            break;
    }
    if( !m_pIndex.IsEmpty() )
        oss << "[expr]";
    oss << " }";
    return oss.str();
}

std::string CStDirectAddressNode::GetSignature() const
{ return m_strAddress; }

std::string CStArrayRepeatNode::GetNodeInfo() const
{
    std::ostringstream oss;
    oss << "Repeat{ count: " << m_iCount << ", element ";
    if( !m_pElement.IsEmpty() )
        oss << "set";
    else
        oss << "none";
    oss << " }";
    return oss.str();
}

bool CStArrayRepeatNode::IsSymbolResolved() const
{
    return array_init::IsStInitValueResolved( m_pElement );
}

gint32 CStArrayRepeatNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    return array_init::ResolveStInitValue(
        pctx, iKind, m_pElement );
}

bool CStNamespaceDecl::IsGlobalScope() const 
{ return m_pSymbol->m_strName.empty(); }

bool CStNamespaceDecl::IsNamedNamespace() const
{ return !m_pSymbol->m_strName.empty(); }

gint32 CStNamespaceDecl::ResolveUsingNs( void* pctx )
{
    CStScope* pScope = m_pSymbol->m_pDefScope;
    return stc::ResolveUsingNs(
        pctx, ObjPtr( pScope ) );
}


ObjPtr CStNamespaceDecl::ResolvePath(
    const std::vector<std::string>& vecNames,
    void* pctx )
{
    size_t iPos;
    enumPathStop eReason = pathStopResolved;
    auto pSym = ResolveNsPrefix(
        vecNames, pctx, iPos, eReason );
    if( pSym.IsEmpty() ) 
        return pSym;
    if( eReason != pathStopResolved )
        return ObjPtr();
    return pSym;
}


gint32 CStEnumTypeDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    if( iKind != symDataType )
        return ERROR_FALSE;
    if( pctx == nullptr )
        return -EINVAL;
    if( m_pTypeInit.IsEmpty() )
        return 0;
    CStPrimaryExprNode* pExpr = m_pTypeInit;
    if( pExpr == nullptr )
        return 0;
    return pExpr->ResolveSymbol(
        pctx, symEnumValue );
}

bool CStEnumTypeDeclNode::IsSymbolResolved() const
{
    if( !IsDirectType( m_iDirectType ) )
        return false;
    if( m_pTypeInit.IsEmpty() )
        return true;
    CStPrimaryExprNode* pExpr = m_pTypeInit;
    if( pExpr == nullptr )
        return true;
    return pExpr->IsSymbolResolved();
}


gint32 CStRefTypeDeclNode::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    return ERROR_NOT_IMPL;
}

bool CStNamedvalTypeDeclNode::IsSymbolResolved() const
{
    if( !IsDirectType( m_iDirectType ) )
        return false;
    if( m_pTypeInit.IsEmpty() )
        return true;
    CStExprBase* pExpr = m_pTypeInit;
    if( pExpr == nullptr )
        return true;
    return pExpr->IsSymbolResolved();
}

gint32 CStEnumValueRef::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    if( iKind != symUnknown &&
        ( iKind & ( symEnumValue | symNamedValue ) ) == 0 )
        return ERROR_FALSE;
    if( pctx == nullptr )
        return -EINVAL;

    gint32 ret = 0;
    do{
        if( IsSymbolResolved() )
            break;
        auto pCtx = reinterpret_cast
            < CStParseContext* >( pctx );
        auto& ost = pCtx->m_oSymTab;
        if( m_hDeclNode == INVALID_HANDLE &&
            m_strQualified.size() )
        {
            std::vector< stdstr > vecComps =
                ost.BreakdownQualified( m_strQualified );
            auto pScope = ost.GetCurrentScope();
            SymPtr pSym;
            gint32 iType = -1;

            ObjPtr pDirectType;
            ret = ResolveTypeToDirectType(
                pCtx, vecComps, symDataType,
                pScope, pSym, iType, pDirectType );
            if( ERROR( ret ) )
                break;

            CStAstNodeBase* pAst =
                GetStObj( m_hDeclNode );
            if( m_hDeclNode == INVALID_HANDLE )
                m_hDeclNode = GetStHandle( pDirectType );
            else if( pAst->GetObjId() !=
                pDirectType->GetObjId() )
            {
                ret = ERROR_FALSE;
                break;
            }
        }
        else if( m_hDeclNode == INVALID_HANDLE )
        {
            // an unqualified enum value used outside its own
            // enum declaration, e.g. 'x : Color := red'
            SymPtr pSym;
            gint32 iOffset = -1;
            ret = ResolveSymbolicRef(
                pCtx, m_strValue, pSym, iOffset );
            if( ERROR( ret ) )
                break;

            // ResolveSymbolicRef does not filter symbol
            // kinds, so a variable named like the value
            // could shadow it
            CStAstNodeBase* pAst =
                GetStObj( m_hDeclNode );
            if( pSym->m_eKind != symEnumValue ||
                pSym->m_hDeclNode == INVALID_HANDLE ||
                pAst->GetClsid() !=
                    clsid( CStEnumTypeDeclNode ) )
            {
                ret = ERROR_FALSE;
                break;
            }
            m_hDeclNode = pSym->m_hDeclNode;
        }

        if( m_hDeclNode == INVALID_HANDLE )
        {
            ret = -ENOENT;
            break;
        }

        CStEnumTypeDeclNode* petd =
            GetStObj( m_hDeclNode );
        if( petd == nullptr )
        {
            ret = -EFAULT;
            break;
        }
        auto& vecNames = petd->m_vecValNames;
        size_t i = 0;
        for( ; i < vecNames.size(); i++ )
        {
            if( petd->m_vecValNames[ i ] ==
                m_strValue )
                break;
        }
        if( i == vecNames.size() )
        {
            ret = ERROR_FALSE;
            break;
        }
        m_iIndex = i;
    }while( 0 );
    return ret;
}

gint32 CStNamedvalValueRef::ResolveSymbol(
    void* pctx, enumSymKind iKind )
{
    if( iKind != symUnknown &&
        ( iKind & symNamedValue ) == 0 )
        return ERROR_FALSE;
    if( pctx == nullptr )
        return -EINVAL;

    gint32 ret = 0;
    do{
        if( IsSymbolResolved() )
            break;
        auto pCtx = reinterpret_cast
            < CStParseContext* >( pctx );
        auto& ost = pCtx->m_oSymTab;
        if( m_hDeclNode == INVALID_HANDLE &&
            m_strQualified.size() )
        {
            std::vector< stdstr > vecComps =
                ost.BreakdownQualified( m_strQualified );

            auto pScope = ost.GetCurrentScope();
            SymPtr pSym;
            gint32 iType = -1;

            ObjPtr pDirectType;
            ret = ResolveTypeToDirectType(
                pCtx, vecComps, symDataType,
                pScope, pSym, iType, pDirectType );
            if( ERROR( ret ) )
                break;

            CStAstNodeBase* pAst =
                GetStObj( m_hDeclNode );

            if( m_hDeclNode == INVALID_HANDLE )
                m_hDeclNode =
                    GetStHandle( pDirectType );
            else if( pAst->GetObjId() !=
                pDirectType->GetObjId() )
            {
                ret = ERROR_FALSE;
                break;
            }
        }
        else if( m_hDeclNode == INVALID_HANDLE )
        {
            // an unqualified named value, e.g. 'Name' in an
            // initializer
            SymPtr pSym;
            gint32 iOffset = -1;
            ret = ResolveSymbolicRef(
                pCtx, m_strValue, pSym, iOffset );
            if( ERROR( ret ) )
                break;

            // ResolveSymbolicRef does not filter symbol
            // kinds, so a variable named like the value
            // could shadow it

            CStAstNodeBase* pAst =
                GetStObj( pSym->m_hDeclNode );
            if( pSym->m_eKind != symNamedValue ||
                pSym->m_hDeclNode == INVALID_HANDLE ||
                pAst->GetClsid() !=
                    clsid( CStNamedvalTypeDeclNode ) )
            {
                ret = ERROR_FALSE;
                break;
            }
            m_hDeclNode = pSym->m_hDeclNode;
        }

        if( m_hDeclNode == INVALID_HANDLE )
        {
            ret = -ENOENT;
            break;
        }

        CStNamedvalTypeDeclNode* pntd =
            GetStObj( m_hDeclNode );

        if( pntd == nullptr )
        {
            ret = -EFAULT;
            break;
        }
        auto& vecNames = pntd->m_vecValNames;
        size_t i = 0;
        for( ; i < vecNames.size(); i++ )
        {
            if( pntd->m_vecValNames[ i ] ==
                m_strValue )
                break;
        }
        if( i == vecNames.size() )
        {
            ret = ERROR_FALSE;
            break;
        }
        m_iIndex = i;
    }while( 0 );
    return ret;
}

// ========================================================================
// Default implementations for AST nodes
// These use base class dummy implementation via override
// ========================================================================

#define IMPL_GETNODEINFO(ClsName) \
std::string ClsName::GetNodeInfo() const \
{ \
    return ""; \
}

#define IMPL_GETSIGNATURE(ClsName) \
std::string ClsName::GetSignature() const \
{ \
    return ""; \
}

// Expression nodes
IMPL_GETNODEINFO( CStExprBase )
IMPL_GETSIGNATURE( CStExprBase )
IMPL_GETNODEINFO( CStLiteralExpr )
// CStIdentifierExpr has inline impl in header
IMPL_GETNODEINFO( CStBinaryExpr )
IMPL_GETNODEINFO( CStUnaryExpr )
// CStCallExpr has explicit implementation
IMPL_GETNODEINFO( CStSubscriptList )
IMPL_GETNODEINFO( CStMemberAccessExpr )
IMPL_GETNODEINFO( CStInvocationExpr )
IMPL_GETNODEINFO( CStDereferenceExpr )
IMPL_GETNODEINFO( CStPointerMemberExpr )

// L-value wrapper nodes (explicit implementations above)
// CStLValueNode has explicit implementation
// CStLValueExtNode has explicit implementation

// Type nodes
IMPL_GETNODEINFO( CStTypeNode )
IMPL_GETSIGNATURE( CStTypeNode )
IMPL_GETNODEINFO( CStConstValueNode )
IMPL_GETNODEINFO( CStEnumValueRef )
IMPL_GETNODEINFO( CStNamedvalValueRef )
IMPL_GETNODEINFO( CStAmbiguousValueRef )
IMPL_GETNODEINFO( CStArrayTypeDeclNode )
IMPL_GETNODEINFO( CStStructTypeDeclNode )
// CStDataTypeDeclNode has explicit implementation
// CStTypeDeclNode has explicit implementation
IMPL_GETNODEINFO( CStPointerTypeNode )
IMPL_GETNODEINFO( CStReferenceTypeNode )
IMPL_GETNODEINFO( CStDerivedTypeNode )

// Variable declaration
IMPL_GETNODEINFO( CStVarDeclNode )

// Statement nodes
IMPL_GETNODEINFO( CStStmtNode )
IMPL_GETNODEINFO( CStAssignStmt )
IMPL_GETNODEINFO( CStCallStmt )
IMPL_GETNODEINFO( CStIfStmt )
IMPL_GETNODEINFO( CStForStmt )
IMPL_GETNODEINFO( CStWhileStmt )
IMPL_GETNODEINFO( CStRepeatStmt )
IMPL_GETNODEINFO( CStCaseStmt )
IMPL_GETNODEINFO( CStPragmaStmt )

// POU declaration nodes
IMPL_GETNODEINFO( CStPouDeclNode )
IMPL_GETNODEINFO( CStProgramDecl )
IMPL_GETNODEINFO( CStClassDecl )
IMPL_GETNODEINFO( CStFunctionDecl )
IMPL_GETNODEINFO( CStMethodDecl )
IMPL_GETNODEINFO( CStMethodPrototype )
IMPL_GETNODEINFO( CStPropertyDecl )
IMPL_GETNODEINFO( CStPropertyPrototype )

// Other declaration nodes
IMPL_GETNODEINFO( CStNamespaceDecl )
IMPL_GETNODEINFO( CStInterfaceDecl )
IMPL_GETNODEINFO( CStVarConfigDecl )
IMPL_GETNODEINFO( CStTaskConfigNode )
IMPL_GETNODEINFO( CStTaskConfigListNode )
IMPL_GETNODEINFO( CStUsingDirective )
IMPL_GETNODEINFO( CStAccessDeclNode )
IMPL_GETNODEINFO( CStAccessDeclListNode )
IMPL_GETNODEINFO( CStAccessDeclsNode )
IMPL_GETNODEINFO( CStGlobalVarDeclsNode )
IMPL_GETNODEINFO( CStConfigDeclNode )
IMPL_GETNODEINFO( CStDeclsNode )
IMPL_GETNODEINFO( CStSingleResourceDeclNode )
IMPL_GETNODEINFO( CStResourceDeclNode )
IMPL_GETNODEINFO( CStResourceDeclListNode )
IMPL_GETNODEINFO( CStResourceSectionNode )

#undef IMPL_GETNODEINFO

} // namespace stc

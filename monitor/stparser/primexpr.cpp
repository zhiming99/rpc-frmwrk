/*
 * =====================================================================================
 *
 *       Filename:  primexpr.cpp
 *
 *    Description:  
 *
 *        Version:  1.0
 *        Created:  11/14/2026 05:38:33 PM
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
#include "stsymtab.h"
#include "st_parser_ext.h"

namespace stc
{

bool IsDerivedType( gint32 iType );

namespace primary_expr
{

static gint32 FindStValueIndex(
    const std::vector< stdstr >& vecNames,
    const stdstr& strValue )
{
    for( size_t i = 0; i < vecNames.size(); i++ )
    {
        if( vecNames[ i ] == strValue )
            return ( gint32 )i;
    }
    return -1;
}

static ObjPtr MakeStAmbiguousValueRef( ObjPtr& pRef )
{
    CStEnumValueRef* pref = pRef;
    stdstr strRefText;
    if( pref->m_strQualified.size() )
    {
        strRefText =
            pref->m_strQualified + "#" +
            pref->m_strValue;
    }
    else
    {
        strRefText = pref->m_strValue;
    }
    auto szRefText = strRefText.c_str();
    antlr4::Token* pStart = pref->m_pStart;
    antlr4::Token* pStop = pref->m_pStop; 


    ObjPtr pObj;
    pObj.NewObj( clsid( CStAmbiguousValueRef ) );
    CParamList oParams;
    oParams.Push( std::string(
        szRefText != nullptr ? szRefText : "" ) );
    oParams.SetIntProp( propStRuleId,
        ( stparser::RulePrimary_expr << 16 ) +
        stparser::RuleEnum_value );
    CStAmbiguousValueRef* pavr = pObj;
    pavr->m_pRefInfo = oParams.GetCfg();
    pavr->SetTokens( pStart, pStop );
    pavr->m_pOrigRef = pRef;
    return pObj;
}

ObjPtr BuildStValueRefNode(
    CStParseContext* pCtx, ObjPtr pRef )
{
    if( pCtx == nullptr || pRef.IsEmpty() )
        return ObjPtr();

    CStEnumValueRef* pref = pRef;
    if( pref == nullptr )
        return ObjPtr();

    ObjPtr pObj;
    gint32 ret = 0;
    const char* szRefText = nullptr;
    stdstr strRefText;
    do{
        auto& ost = pCtx->m_oSymTab;
        SymPtr pSym;
        gint32 iType = -1;

        ObjPtr pDirectType;

        if( pref->m_strQualified.size() )
        {
            strRefText =
                pref->m_strQualified + "#" +
                pref->m_strValue;
        }
        else
        {
            strRefText = pref->m_strValue;
        }
        szRefText = strRefText.c_str();

        if( !pref->m_strQualified.empty() )
        {
            // 'Type#name': the qualifier must name a
            // data type
            std::vector< stdstr > vecComps =
                ost.BreakdownQualified(
                    pref->m_strQualified );
            auto pScope = ost.GetCurrentScope();
            ret = ResolveTypeToDirectType(
                pCtx, vecComps, symDataType, pScope,
                pSym, iType, pDirectType );
            if( ERROR( ret ) || pSym.IsEmpty() )
            {
                pObj = MakeStAmbiguousValueRef( pRef );
                break;
            }
        }
        else
        {
            // bare name: could be an enum value, a
            // named value or a variable
            gint32 iOffset = -1;
            ret = ResolveSymbolicRef( pCtx,
                pref->m_strValue, pSym, iOffset );
            if( ERROR( ret ) || pSym.IsEmpty() ||
                pSym->m_hDeclNode == INVALID_HANDLE )
            {
                pObj = MakeStAmbiguousValueRef( pRef );
                break;
            }

            gint32 iClsid =
                GetStObj( pSym->m_hDeclNode )->GetClsid();
            if( iClsid == clsid( CStEnumTypeDeclNode ) )
                iType = stparser::RuleEnum_type_decl;
            else if( iClsid == clsid( CStNamedvalTypeDeclNode ) )
                iType = stparser::RuleNamedval_type_decl;
            else
            {
                // TODO: a variable or another kind of
                // symbol
                pObj = MakeStAmbiguousValueRef( pRef );
                break;
            }
        }

        if( iType == stparser::RuleEnum_type_decl )
        {
            CStEnumTypeDeclNode* petd =
                GetStObj( pSym->m_hDeclNode );
            if( petd == nullptr )
            {
                pObj = MakeStAmbiguousValueRef( pRef );
                break;
            }

            gint32 i = FindStValueIndex(
                petd->m_vecValNames, pref->m_strValue );
            if( i < 0 )
            {
                pCtx->LogError( pref->m_pStart,
                    "Error undeclared enum value '%s'.",
                    szRefText != nullptr ? szRefText : "" );
                ret = -EINVAL;
                break;
            }
            pref->m_hDeclNode = pSym->m_hDeclNode;
            pref->m_iIndex = i;
            pref->SetTokens( pref->m_pStart, pref->m_pStop );
            pObj = pref;
            break;
        }

        if( iType == stparser::RuleNamedval_type_decl )
        {
            CStNamedvalTypeDeclNode* pntd = 
                GetStObj( pSym->m_hDeclNode );
            if( pntd == nullptr )
            {
                pObj = MakeStAmbiguousValueRef( pRef );
                break;
            }

            gint32 i = FindStValueIndex(
                pntd->m_vecValNames, pref->m_strValue );
            if( i < 0 )
            {
                pCtx->LogError( pref->m_pStart,
                    "Error undeclared namedval '%s'.",
                    szRefText != nullptr ? szRefText : "" );
                ret = -EINVAL;
                break;
            }

            ObjPtr pObj;
            pObj.NewObj( clsid( CStNamedvalValueRef ) );
            CStNamedvalValueRef* pnref = pObj;
            pnref->m_strValue = pref->m_strValue;
            pnref->m_strQualified = pref->m_strQualified;
            pnref->m_hDeclNode = pSym->m_hDeclNode;
            pnref->m_iIndex = i;
            pnref->SetTokens( pref->m_pStart, pref->m_pStop );
            break;
        }
    }while( 0 );
    if( !pObj.IsEmpty() && SUCCEEDED( ret ) )
    {
        RegStObj( pObj );
        return pObj;
    }

    pCtx->LogError( pref->m_pStart,
        "Error unknown type for '%s'.",
        szRefText != nullptr ? szRefText : "" );
    return ObjPtr();
}

// Resolve one '.member' step against pCurType and
// return the member's type node in pMemberType.
static gint32 ResolveStMemberStep(
    CStParseContext* pCtx,
    CStTypeDeclNode* pCurType,
    const std::string& strMember,
    CStTypeDeclNode*& pMemberType )
{
    pMemberType = nullptr;
    if( pCtx == nullptr || pCurType == nullptr ||
        strMember.empty() )
        return -EINVAL;

    // the search rules are type-specific: a struct has
    // a fixed member set, an FB/class also searches
    // its EXTENDS chain and implemented interfaces
    ObjPtr pType;
    gint32 ret = pCurType->LookupMember(
        pCtx, strMember, pType );
    if( ERROR( ret ) )
        return ret;

    CStTypeDeclNode* ptd = pType;
    if( ptd == nullptr )
        return -ENOENT;

    if( !ptd->IsSymbolResolved() )
        return -ENOENT;

    pMemberType = ptd;
    return 0;
}

static gint32 ResolveStInvocation(
    CStParseContext* pCtx, ObjPtr& pInvElem,
    ObjPtr& pElemType,
    ObjPtr& pParams )
{
    gint32 ret = 0;
    if( pCtx == nullptr || pInvElem.IsEmpty() ||
        pElemType.IsEmpty() )
        return -EINVAL;
    do{
        CStInvocationExpr* pInv = pInvElem; 
        if( pInv == nullptr )
        {
            ret = -EFAULT;
            break;
        }
        if( pInv->m_strMethod.size() )
        {
            CStPouDeclNode* pou = pElemType;
            if( pou == nullptr )
            {
                ret = -EFAULT;
                break;
            }
            // interface, class, or fb
            ObjPtr pDecl;
            ret = pou->LookupMember( pCtx,
                pInv->m_strMethod, pDecl );
            if( ERROR( ret ) )
                break;
            CStTypeDeclNode* ptd = pDecl;
            if( ptd == nullptr ||
                !ptd->IsSymbolResolved() )
                ret = -ENOENT;
            break;
        }
        
    }while( 0 );
    return ret;
}

gint32 ResolveStSymbolicVariableRef(
    CStParseContext* pCtx,
    CStSymbolicVariableRef* pRef,
    enumSymKind iKind )
{
    if( pCtx == nullptr || pRef == nullptr )
        return -EINVAL;

    // 'NULL' is a constant reference and needs no
    // lookup
    if( pRef->m_bNull || pRef->m_bConstant )
        return 0;
    gint32 ret = 0;

    do{
        std::string strName;
        // 'THIS' and 'SUPER' are not stored by name;
        // prefix them so that ResolveSymbolicRef
        // starts the lookup at the enclosing unit or
        // its base type instead of the current scope
        if( pRef->m_bThis )
            strName = "THIS";
        else if( pRef->m_bSuper )
            strName = "SUPER";
        if( !pRef->m_strQualified.empty() )
        {
            if( !strName.empty() )
                strName += ".";
            strName += pRef->m_strQualified;
        }
        if( !pRef->m_strVarName.empty() )
        {
            if( !strName.empty() )
                strName += ".";
            strName += pRef->m_strVarName;
        }

        if( strName.empty() )
        {
            ret = -EINVAL;
            break;
        }

        SymPtr pSym;
        gint32 iOffset = -1;

        auto& ost = pCtx->m_oSymTab;
        std::vector< std::string > vecNames =
            ost.BreakdownQualified( strName );
        if( vecNames.empty() )
        {
            ret = -EINVAL;
            break;
        }

        CStScope* pScope = ost.GetCurrentScope();
        ret = ResolveSymbolicRef( pCtx,
            vecNames, pSym, iOffset, pScope, iKind );

        // The components the scope lookup could
        // not bind. A bound prefix with leftover
        // components is a member path, not a
        // forward reference: 'obj.member' is
        // parsed as the qualified name 'obj' plus
        // the name 'member', and 'member' lives
        // in obj's type, not in a scope.  Turn
        // the leftover components into member
        // accesses, prepend them to the parsed
        // chain, and reduce the name to the bound
        // prefix so a later resolution does not
        // produce them again.
        if( ERROR( ret ) )
        {
            if( ret != -ENOENT || pSym.IsEmpty() )
            {
                // fatal error: permanent, or
                // nothing bound
                break;
            }
            if( pSym->m_eKind == symNamespace )
            {
                // a namespace member may still be
                // declared after this reference
                ret = -ENOENT;
                break;
            }
            if( iOffset < 0 ||
                ( size_t )iOffset >= vecNames.size() )
            {
                // partial match without a
                // position: the lookup and this
                // caller disagree
                ret = -EINVAL;
                break;
            }

            std::vector< ObjPtr > vecCut;
            for( size_t i = ( size_t )iOffset;
                i < vecNames.size(); i++ )
            {
                ObjPtr pElem;
                ret = pElem.NewObj(
                    clsid( CStMemberAccessExpr ) );
                if( ERROR( ret ) )
                    break;
                auto pma = ( CStMemberAccessExpr* )pElem;
                pma->m_strMember = vecNames[ i ];
                if( pSym->m_pStart != nullptr )
                    pma->SetTokens(
                        pSym->m_pStart, pSym->m_pStop );
                vecCut.push_back( pElem );
            }
            if( ERROR( ret ) )
                break;

            // keep the parent links the chain
            // had: each element's parent is the
            // one before it
            auto& vecChain = pRef->m_vecMultiElemChain;
            CStAstNodeBase* pPrev = pRef;
            for( auto& pElem : vecCut )
            {
                ( ( CStAstNodeBase* )pElem )->SetParent( pPrev );
                pPrev = ( CStAstNodeBase* )pElem;
            }
            if( !vecChain.empty() )
                ( ( CStAstNodeBase* )vecChain.front() )
                    ->SetParent( pPrev );
            vecChain.insert( vecChain.begin(),
                vecCut.begin(), vecCut.end() );

            // reduce the name to the bound prefix
            size_t uBase =
                ( pRef->m_bThis || pRef->m_bSuper ) ? 1 : 0;
            if( pRef->m_bThis || pRef->m_bSuper )
            {
                // the head is the enclosing instance and has
                // no stored name
                if( ( size_t )iOffset <= uBase )
                    pRef->m_strVarName.clear();
            }
            else if( ( size_t )iOffset > uBase )
            {
                pRef->m_strVarName = vecNames[ iOffset - 1 ];

                std::string strQual;
                size_t i = uBase;
                if( i < ( size_t )iOffset &&
                    vecNames[ i ] == GLOBAL_SCOPE_MARK )
                {
                    strQual = "_";
                    i++;
                }
                for( ; i < ( size_t )iOffset - 1; i++ )
                {
                    if( !strQual.empty() )
                        strQual += ".";
                    strQual += vecNames[ i ];
                }
                pRef->m_strQualified = strQual;
            }
            ret = 0;
        }

        // the type the remaining path starts from
        auto& vecChain = pRef->m_vecMultiElemChain;
        CStTypeDeclNode* pCurType = nullptr;
        if( pSym->m_eKind == symVariable )
        {
            ObjPtr pAst =
                GetStObj( pSym->m_hDeclNode );
            if( pSym->m_hDeclNode != INVALID_HANDLE &&
                pAst->GetClsid() ==
                    clsid( CStVarDeclNode ) )
            {
                CStVarDeclNode* pVar = pAst;
                if( pVar->m_hType != INVALID_HANDLE )
                    pCurType =
                        GetStObj( pVar->m_hType );
            }
        }
        else if( pSym->m_eKind == symFunction )
        {
            CStFunctionDecl* pFunc = 
                GetStObj( pSym->m_hDeclNode );
            if( !pFunc->m_bReturn && vecChain.size() )
            {
                pCtx->LogError( pRef->m_pStart,
                    "Error invalid use of function "
                    "without return value. %s",
                    pRef->m_strVarName.c_str() );
                ret = -EINVAL;
                break;
            }
            else if( pFunc->m_pReturnType.IsEmpty() )
            {
                ret = -ENOENT;
                break;
            }
            pCurType = pFunc->m_pReturnType;
        }
        else
        {
            pCurType = GetStObj( pSym->m_hDeclNode );
        }

        // resolve the type along the
        // multi-element chain; the components cut
        // off the name above are already its
        // leading elements
        size_t iElem = 0;
        while( iElem < vecChain.size() )
        {
            if( pCurType == nullptr )
            {
                // TODO:emit error type mismatch
                ret = -EINVAL;
                break;
            }
            if( IsDerivedType( pCurType->m_iTypeId ) )
                pCurType = GetStObj(
                    pCurType->m_hDirectType );
            if( pCurType == nullptr )
            {
                // TODO:emit unexpected error
                ret = -EINVAL;
                break;
            }
            if( !pCurType->IsSymbolResolved() )
            {
                ret = -ENOENT;
                break;
            }

            ObjPtr pElem = vecChain[ iElem++ ];
            auto iClsid = pElem->GetClsid();
            if( iClsid == clsid( CStSubscriptList ) )
            {
                auto tclsid = pCurType->GetClsid();
                if( tclsid == clsid(
                    CStAmbiguousTypeDeclNode ) )
                {
                    ret = -ENOENT;
                    break;
                }
                else if( tclsid !=
                    clsid( CStArrayTypeDeclNode ) )
                {
                    // TODO:emit error type mismatch
                    ret = -EINVAL;
                    break;
                }

                if( pCurType->m_iDirectType == -1 )
                {
                    // unresolved symbol
                    ret = -ENOENT;
                    break;
                }
                auto pRangeList = ( CStSubrangeListNode* )
                    pCurType->m_pTypeData;
                if( pRangeList == nullptr )
                {
                    // TODO: unexpected error
                    ret = -EFAULT;
                    break;
                }
                auto psl = ( CStSubscriptList* )pElem;

                if( !psl->IsSymbolResolved() )
                {
                    ret = -ENOENT;
                    break;
                }

                if( pRangeList->m_vecRanges.size() !=
                    psl->m_vecIndices.size() )
                {
                    // TODO: emit array dimension mismatch.
                    ret = -EINVAL;
                    break;
                }
                pCurType = GetStObj(
                    pCurType->m_hDirectType );
            }
            else if( iClsid ==
                clsid( CStMemberAccessExpr ) )
            {
                auto pelem = ( CStMemberAccessExpr* )pElem;
                CStTypeDeclNode* pType = nullptr;
                ret = ResolveStMemberStep( pCtx, pCurType,
                    pelem->m_strMember, pType );
                if( ERROR( ret ) )
                    break;
                // what CStMemberAccessExpr::IsSymbolResolved
                // and the later passes look at
                pelem->m_hDeclNode = pType->GetHandle();
                pCurType = pType;
            }
            else if( iClsid ==
                clsid( CStInvocationExpr ) )
            {
                auto pInv =
                    ( CStInvocationExpr* )pElem;
                ObjPtr pType = pCurType;
                ret = ResolveStInvocation(
                    pCtx, pElem, pType,
                    pInv->m_pParamList );
                if( ERROR( ret ) )
                    break;
            }
            else
            {
                // TODO: emit unexpected error
                ret = -EINVAL;
                break;
            }
        }
        if( ERROR( ret ) )
            break;
        pRef->m_hDeclNode = pSym->m_hDeclNode;
        pRef->m_bFb = ( pSym->m_eKind == symFunctionBlock );
        pRef->m_bClass = ( pSym->m_eKind == symClass );

    }while( 0 );

    return ret;
}

}  // namespace primary_expr

}  // namespace stc
